/*
 * Stepper.c
 * 步进电机 STEP 脉冲驱动实现（DRV8434 双路，基于 eTMR0 硬件 PWM）
 *
 * 概述：
 *   eTMR0 工作于 PWM 模式，计数器自由运行，两路 STEP 通道由 CHMASK 门控：
 *   启动 / 停止均在溢出中断的周期边界生效，保证每个 STEP 脉冲完整、脉冲数精确；
 *   预分频固定 1/128，改频只更新 MOD，输出中调频在下一周期边界加载，无毛刺；
 *   continuous 模式不计数，持续输出直到 Stepper_Stop()。
 *   引脚：M1_STEP PTB13(eTMR0_CH1)，M2_STEP PTD15(eTMR0_CH0)。
 */
#include <stddef.h>

#include "Stepper.h"
#include "DRV8434.h"
#include "sdk_project_config.h"
#include "etmr_hw_access.h"

stepper_runtime_t motor[2];
static uint8_t  s_maskEn;         /* CHMASK 使能位图：1=强制低电平 */
static uint32_t s_freqHz;         /* 当前实际输出频率 */
static bool     s_initialized;

/* 内部辅助函数声明 */
static uint32_t Stepper_GetSourceClockHz(void);
static stepper_status_t Stepper_ApplyFrequency(uint32_t freqHz, bool immediate);
static stepper_status_t Stepper_StartOutput(stepper_motor_t motorins,
                                            uint32_t pulses,
                                            uint8_t continuous,
                                            uint8_t chanfreq);
static void Stepper_ApplyRampFrequency(uint8_t motorins, uint32_t index);
static void Stepper_ChannelMask(uint8_t motorins);
static void Stepper_ChannelUnmask(uint8_t motorins);
static void Stepper_UpdateTofIrq(void);
static void Stepper_TofIsr(void);

/* 读取 eTMR 计数器的源时钟频率（预分频之前，单位 Hz） */
static uint32_t Stepper_GetSourceClockHz(void)
{
    uint32_t clkPrs;

    clkPrs = (uint32_t)eTMR_GetClkPrs(g_etmrBase[STEPPER_ETMR_INSTANCE]) + 1U;
    return eTMR_DRV_GetFrequency(STEPPER_ETMR_INSTANCE) * clkPrs;
}

/* 更新 eTMR0 周期寄存器以实现目标频率；immediate=空闲立即对齐，=输出中下一周期边界加载 */
static stepper_status_t Stepper_ApplyFrequency(uint32_t freqHz, bool immediate)
{
    stepper_status_t status;
    uint32_t srcHz;
    uint32_t denom;
    uint32_t ticks;

    srcHz = Stepper_GetSourceClockHz();
    if ((srcHz == 0U) )  //|| (freqHz < STEPPER_FREQ_MIN_HZ) || (freqHz > STEPPER_FREQ_MAX_HZ))
    {
        status = STEPPER_STATUS_PARAM;
    }
    else
    {
        /* 周期计数值 = 源时钟 / 128 / 目标频率，四舍五入 */
        denom = STEPPER_PRESCALER_DIV * freqHz;
        ticks = (srcHz + (denom >> 1U)) / denom;
        if ((ticks > STEPPER_MOD_MAX) || (ticks < 2U))
        {
            status = STEPPER_STATUS_PARAM;
        }
        else if (eTMR_DRV_UpdatePwmPeriod(STEPPER_ETMR_INSTANCE,
                                          eTMR_PWM_PERIOD_IN_TICKS,
                                          ticks) != STATUS_SUCCESS)
        {
            status = STEPPER_STATUS_PARAM;
        }
        else
        {
            if (immediate)
            {
                /* 空闲：停止计数器并清零对齐，立即加载新周期，避免异常长周期 */
                eTMR_DRV_Disable(STEPPER_ETMR_INSTANCE);
                eTMR_SetCntVal(g_etmrBase[STEPPER_ETMR_INSTANCE], 0U);
                eTMR_DRV_ClearTofFlag(STEPPER_ETMR_INSTANCE);
                eTMR_DRV_SyncWithSoftTrigger(STEPPER_ETMR_INSTANCE);
                eTMR_DRV_Enable(STEPPER_ETMR_INSTANCE);
            }
            else
            {
                /* 输出中：置 LDOK，由硬件在下一周期边界加载，当前脉冲保持完整 */
                (void)eTMR_DRV_SetLdok(STEPPER_ETMR_INSTANCE);
            }

            denom = STEPPER_PRESCALER_DIV * ticks;
            s_freqHz = (srcHz + (denom >> 1U)) / denom;
            status = STEPPER_STATUS_OK;
        }
    }

    return status;
}

/*
 * 计算并加载第 index 个脉冲对应的变频率输出频率（下一个周期边界生效）。
 * 脉冲序号 0~total/2 由起始频率线性升至峰值，total/2~total 再线性降回起始频率，
 * 每输出 1 个脉冲频率变化 (峰值-起始)/(total/2) Hz。
 */
static void Stepper_ApplyRampFrequency(uint8_t motorins, uint32_t index)
{
    uint32_t total;
    uint32_t half;
    uint32_t span;
    uint32_t freq;

    total = pMotor(motorins)->total;
    half = total >> 1U;
    if (half == 0U)
    {
        return;
    }

    if (index > total)
    {
        index = total;
    }

    span = STEPPER_RAMP_PEAK_FREQ_HZ - STEPPER_RAMP_START_FREQ_HZ;
    if (index <= half)
    {
        /* 上升段：起始频率 -> 峰值频率 */
        freq = STEPPER_RAMP_START_FREQ_HZ + (span * index) / half;
    }
    else
    {
        /* 下降段：峰值频率 -> 起始频率 */
        freq = STEPPER_RAMP_START_FREQ_HZ + (span * (total - index)) / half;
    }

    (void)Stepper_ApplyFrequency(freq, false);
}

/* 通过 CHMASK 把指定通道强制为低电平（立刻生效） */
static void Stepper_ChannelMask(uint8_t motorins)
{
    s_maskEn |= s_chMask[motorins];
    (void)eTMR_DRV_SetChnOutMask(STEPPER_ETMR_INSTANCE, s_maskEn, 0U, true);
}

/* 通过 CHMASK 放开指定通道，恢复 PWM 输出（立刻生效） */
static void Stepper_ChannelUnmask(uint8_t motorins)
{
    s_maskEn &= (uint8_t)(~s_chMask[motorins]);
    (void)eTMR_DRV_SetChnOutMask(STEPPER_ETMR_INSTANCE, s_maskEn, 0U, true);
}

/* 按两电机状态打开 / 关闭 eTMR0 溢出中断，全部空闲时关闭以降低负载 */
static void Stepper_UpdateTofIrq(void)
{
    if ((pMotor(STEPPER_M1)->state != STEPPER_STATE_IDLE) ||
        (pMotor(STEPPER_M2)->state != STEPPER_STATE_IDLE))
    {
        eTMR_DRV_EnableTofInt(STEPPER_ETMR_INSTANCE);
        INT_SYS_EnableIRQ(eTMR0_Ovf_IRQn);
    }
    else
    {
        eTMR_DRV_DisableTofInt(STEPPER_ETMR_INSTANCE);
        INT_SYS_DisableIRQ(eTMR0_Ovf_IRQn);
    }
}

/* eTMR0 溢出（周期边界）中断：放开启动请求、递减剩余脉冲数、到 0 或停止请求时拉低引脚；连续模式不计数 */
static void Stepper_TofIsr(void)
{
    uint8_t i;

    eTMR_DRV_ClearTofFlag(STEPPER_ETMR_INSTANCE);

    for (i = 0U; i < (uint8_t)STEPPER_MOTOR_NUM; i++)
    {
        if (pMotor(i)->state == STEPPER_STATE_STARTING)
        {
            /* 在周期边界放开通道，保证首个脉冲完整 */
            Stepper_ChannelUnmask(i);
            pMotor(i)->state = STEPPER_STATE_RUNNING;

            /* 变频率：预置第 2 个脉冲的频率，使其恰好按每脉冲步幅生效 */
            if ((pMotor(i)->chanFreq != 0U) && (pMotor(i)->total >= 2U))
            {
                Stepper_ApplyRampFrequency(i, 1U);
            }
        }
        else if (pMotor(i)->state == STEPPER_STATE_RUNNING)
        {
            if (pMotor(i)->stopReq != 0U)
            {
                /* 停止请求：在周期边界拉低引脚并复位状态 */
                Stepper_ChannelMask(i);
                pMotor(i)->remaining = 0U;
                pMotor(i)->total = 0U;
                pMotor(i)->continuous = 0U;
                pMotor(i)->stopReq = 0U;
                pMotor(i)->chanFreq = 0U;
                pMotor(i)->state = STEPPER_STATE_IDLE;
            }
            else if (pMotor(i)->continuous != 0U)
            {
                /* 连续输出：不计数，保持通道放开 */
            }
            else if (pMotor(i)->remaining > 0U)
            {
                /* 定数输出：递减剩余脉冲数，到 0 时拉低引脚 */
                pMotor(i)->remaining--;
                if (pMotor(i)->remaining == 0U)
                {
                    Stepper_ChannelMask(i);
                    pMotor(i)->state = STEPPER_STATE_IDLE;
                    if ((pMotor(i)->chanFreq != 0U) && (pMotor(i)->total >= 2U))
                    {
                        /* 变频率结束：恢复到起始频率，供后续固定频率输出使用 */
                        Stepper_ApplyRampFrequency(i, pMotor(i)->total);
                    }
                    pMotor(i)->total = 0U;
                    pMotor(i)->chanFreq = 0U;
                    }
                else if ((pMotor(i)->chanFreq != 0U) && (pMotor(i)->total >= 2U))
                {
                    /* 变频率：预置后续脉冲频率，每个脉冲按步幅升 / 降一次 */
                    Stepper_ApplyRampFrequency(i, pMotor(i)->total - pMotor(i)->remaining + 1U);
                }
                else
                {
                    /* 固定频率：不做处理 */
                }
            }
            else
            {
                /* 防御：状态未复位时保证输出拉低 */
                Stepper_ChannelMask(i);
                pMotor(i)->continuous = 0U;
                pMotor(i)->chanFreq = 0U;
                pMotor(i)->total = 0U;
                pMotor(i)->state = STEPPER_STATE_IDLE;
            }
        }
        else
        {
            /* 空闲：无需处理 */
        }
    }

    /* 全部空闲时关闭溢出中断 */
    if ((pMotor(STEPPER_M1)->state == STEPPER_STATE_IDLE) &&
        (pMotor(STEPPER_M2)->state == STEPPER_STATE_IDLE))
    {
        Stepper_UpdateTofIrq();
    }
}

/* 启动电机输出 STEP 脉冲的内部实现：continuous=0 定数输出，=1 连续输出；方向由 SetDir 预先设置 */
static stepper_status_t Stepper_StartOutput(stepper_motor_t motorins,
                                            uint32_t pulses,
                                            uint8_t continuous,
                                            uint8_t chanfreq)
{
    stepper_status_t status;

    if (!s_initialized){
        status = STEPPER_STATUS_NOT_INIT;
    }else if ((uint32_t)motorins >= (uint32_t)STEPPER_MOTOR_NUM){
        status = STEPPER_STATUS_PARAM;
    }else if (chanfreq > 1U){
        status = STEPPER_STATUS_PARAM;
    }else if ((continuous == 0U) && (pulses == 0U)){
        status = STEPPER_STATUS_OK;
    }
    else
    {
        INT_SYS_DisableIRQGlobal();

        if (pMotor(motorins)->state != STEPPER_STATE_IDLE)
        {
            status = STEPPER_STATUS_BUSY;
        }
        else
        {
            bool allIdle;
            uint8_t chanFreq;

            /* 变频率仅作用于定数输出；连续输出保持固定频率 */
            chanFreq = (continuous == 0U) ? chanfreq : 0U;
            allIdle = (pMotor(STEPPER_M1)->state == STEPPER_STATE_IDLE) &&
                      (pMotor(STEPPER_M2)->state == STEPPER_STATE_IDLE);

            /* 方向已由 Stepper_Mx_SetDir 建立，这里只启动脉冲输出 */
            pMotor(motorins)->remaining = pulses;
            pMotor(motorins)->total = pulses;
            pMotor(motorins)->continuous = continuous;
            pMotor(motorins)->stopReq = 0U;
            pMotor(motorins)->chanFreq = chanFreq;
            pMotor(motorins)->state = STEPPER_STATE_STARTING;

            if ((chanFreq != 0U) && (pulses >= 2U))
            {
                /* 变频率输出：先回到起始频率，再由中断逐脉冲升 / 降频 */
                (void)Stepper_ApplyFrequency(STEPPER_RAMP_START_FREQ_HZ, allIdle);
            }

            /* 清除残留标志，保证从下一个周期边界开始 */
            eTMR_DRV_ClearTofFlag(STEPPER_ETMR_INSTANCE);
            INT_SYS_ClearPending(eTMR0_Ovf_IRQn);
            eTMR_DRV_EnableTofInt(STEPPER_ETMR_INSTANCE);
            INT_SYS_EnableIRQ(eTMR0_Ovf_IRQn);

            status = STEPPER_STATUS_OK;
        }

        INT_SYS_EnableIRQGlobal();
    }

    return status;
}

/* ------------------------------ 对外接口 ------------------------------ */

/* 初始化驱动：固定预分频、两路 STEP 拉低、应用默认频率、安装溢出中断（初始关闭） */
void Stepper_Init(void)
{
    uint8_t i;

    /* 先关闭溢出中断，避免残留中断打断配置 */
    INT_SYS_DisableIRQ(eTMR0_Ovf_IRQn);
    eTMR_DRV_DisableTofInt(STEPPER_ETMR_INSTANCE);

    for (i = 0U; i < (uint8_t)STEPPER_MOTOR_NUM; i++)
    {
        pMotor(i)->state = STEPPER_STATE_IDLE;
        pMotor(i)->remaining = 0U;
        pMotor(i)->total = 0U;
        pMotor(i)->continuous = 0U;
        pMotor(i)->stopReq = 0U;
        pMotor(i)->chanFreq = 0U;
    }
    s_maskEn = (uint8_t)(s_chMask[STEPPER_M1] | s_chMask[STEPPER_M2]);
    s_freqHz = 0U;
    s_initialized = false;

    /* eTMR0 必须已在 Board_Init() 中完成初始化 */
    if (etmrStatePtr[STEPPER_ETMR_INSTANCE] != NULL)
    {
        /* 固定预分频 1/128，运行中改频只改 MOD */
        eTMR_SetClkPrs(g_etmrBase[STEPPER_ETMR_INSTANCE],
                       (uint8_t)(STEPPER_PRESCALER_DIV - 1U));

        /* 上电先把两路 STEP 强制拉低，避免无效脉冲 */
        (void)eTMR_DRV_SetChnOutMask(STEPPER_ETMR_INSTANCE, s_maskEn, 0U, true);

        /* 两路独立 PWM、右对齐、50% 占空比 */
        for (i = 0U; i < (uint8_t)STEPPER_MOTOR_NUM; i++)
        {
            (void)eTMR_DRV_UpdatePwmChannel(STEPPER_ETMR_INSTANCE,
                                            s_channel[i],
                                            STEPPER_DUTY_50PCT,
                                            0U);
        }
        eTMR_DRV_SyncWithSoftTrigger(STEPPER_ETMR_INSTANCE);

        /* 应用默认频率（空闲状态） */
        s_initialized = true;
        (void)Stepper_SetFrequency(STEPPER_DEFAULT_FREQ_HZ);

        /* 计数器自由运行，通道输出完全由 CHMASK 门控 */
        eTMR_DRV_Enable(STEPPER_ETMR_INSTANCE);
        eTMR_DRV_ClearTofFlag(STEPPER_ETMR_INSTANCE);

        /* 安装溢出中断处理函数并设优先级，初始关闭 */
        INT_SYS_InstallHandler(eTMR0_Ovf_IRQn, Stepper_TofIsr, NULL);
        INT_SYS_SetPriority(eTMR0_Ovf_IRQn, 2U);
        eTMR_DRV_DisableTofInt(STEPPER_ETMR_INSTANCE);
        INT_SYS_ClearPending(eTMR0_Ovf_IRQn);
        INT_SYS_DisableIRQ(eTMR0_Ovf_IRQn);
    }
}

/* 设置 STEP 频率：空闲立即生效，输出中下一周期边界生效 */
stepper_status_t Stepper_SetFrequency(uint32_t freqHz)
{
    stepper_status_t status;
    bool idle;

    if(!s_initialized){
        status = STEPPER_STATUS_NOT_INIT;
    }
    // else if ((freqHz < STEPPER_FREQ_MIN_HZ) || (freqHz > STEPPER_FREQ_MAX_HZ)){
    //     status = STEPPER_STATUS_PARAM;
    // }
    else
    {
        INT_SYS_DisableIRQGlobal();
        idle = (pMotor(STEPPER_M1)->state == STEPPER_STATE_IDLE) &&
               (pMotor(STEPPER_M2)->state == STEPPER_STATE_IDLE);
        status = Stepper_ApplyFrequency(freqHz, idle);
        INT_SYS_EnableIRQGlobal();
    }

    return status;
}


uint32_t Stepper_GetFrequency(void)
{
    return s_freqHz;
}


/* 按当前方向启动电机输出指定数量脉冲（非阻塞）；chanfreq=0 固定频率，=1 输出中先升后降频 */
stepper_status_t Stepper_Start(stepper_motor_t motorins, uint32_t pulses, uint8_t chanfreq)
{
    return Stepper_StartOutput(motorins, pulses, 0U, chanfreq);
}

/* 按当前方向启动电机连续输出脉冲（非阻塞），直到 Stepper_Stop() */
stepper_status_t Stepper_RunContinuous(stepper_motor_t motorins)
{
    return Stepper_StartOutput(motorins, 0U, 1U, 0U);
}

/* 停止电机：STARTING 直接取消，RUNNING 在当前脉冲结束后的周期边界停止 */
stepper_status_t Stepper_Stop(stepper_motor_t motorins)
{
    stepper_status_t status;

    if (!s_initialized){
        status = STEPPER_STATUS_NOT_INIT;
    }
    else if ((uint32_t)motorins >= (uint32_t)STEPPER_MOTOR_NUM){
        status = STEPPER_STATUS_PARAM;
    }
    else
    {
        INT_SYS_DisableIRQGlobal();

        if (motor[motorins].state == STEPPER_STATE_STARTING)
        {
            /* 尚未放开通道，直接取消，不产生脉冲 */
            pMotor(motorins)->state = STEPPER_STATE_IDLE;
            pMotor(motorins)->remaining = 0U;
            pMotor(motorins)->total = 0U;
            pMotor(motorins)->continuous = 0U;
            pMotor(motorins)->stopReq = 0U;
            pMotor(motorins)->chanFreq = 0U;
            Stepper_UpdateTofIrq();
        }
        else if (pMotor(motorins)->state == STEPPER_STATE_RUNNING)
        {
            /* 置停止请求，在周期边界停止，避免截断 STEP 高电平 */
            pMotor(motorins)->stopReq = 1U;
        }
        else
        {
            /* 空闲：无需处理 */
        }

        INT_SYS_EnableIRQGlobal();
        status = STEPPER_STATUS_OK;
    }

    return status;
}




