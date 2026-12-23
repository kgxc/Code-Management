/*
 * Timer.c
 * 基于 pTMR0 的系统软件定时器实现
 *
 * 分层设计：
 *   硬件层：pTMR0 通道 0 工作在自动重装递减计数模式，周期 10ms，作为周期任务时基；
 *           pTMR0 通道 1 工作在自动重装递减计数模式，周期 1ms，作为软件定时器时基；
 *   中断层：各自清除 TIF 标志并累加本通道时基计数，执行时间恒定且极短，
 *           不访问任何软件定时器数据结构；
 *   应用层：主循环调用 TIMER_TaskProcess() 完成周期任务与软件定时器回调派发。
 *
 * 关键设计：
 *   1) pTMR0 使用固定 SLOW_BUS 总线时钟（本工程 FIRC 80MHz，slowBusDiv=/2，
 *      即 40MHz）。10ms / 1ms 计数值在 TIMER_Init() 中按实际总线频率计算，
 *      不写死，修改系统时钟后无需改动本模块；
 *   2) 时基为 32 位无符号计数，到期判断使用 "now - start >= elapsed"，
 *      天然兼容计数回绕（1ms * 2^32 约 49.7 天）；
 *   3) 软件定时器为一次性定时器：到时回调执行后自动清除计时数据；
 *      回调内重新 Set_Timer() 则保留新定时（通过序号识别）；
 *   4) 软件定时器池固定容量、无动态内存；中断只写 1ms 时基计数，
 *      主循环独占池状态，二者无共享数据，无需临界区；
 *   5) 中断中不调用任何阻塞/打印接口，符合前后台系统中断短小原则。
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "Timer.h"
#include "clock.h"
#include "interrupt_manager.h"



/* 10ms 时基计数：仅中断累加，主循环读取 */
static volatile uint32_t s_tick10ms = 0U;

/* 1ms 软件定时器时基计数：仅中断累加，主循环读取 */
static volatile uint32_t s_tick1ms = 0U;

/* 软件定时器池：以回调函数指针为唯一键，固定容量、无动态内存 */
typedef struct
{
    TimerCallback_t cbfunc;    /* 回调指针，NULL 表示槽位空闲 */
    uint32_t        startMs;   /* 启动时刻（1ms 时基） */
    uint32_t        elapsedMs; /* 定时时长（ms） */
    uint32_t        sequence;  /* 启动序号，用于识别回调内重新 Set_Timer */
} timer_slot_t;

static timer_slot_t s_timerPool[TIMER_SOFT_MAX];
static bool         s_softTimerReady = false;

/* 各周期任务的上次执行时刻（10ms tick），仅主循环访问 */
static uint32_t s_lastTick10ms = 0U;
static uint32_t s_lastTick20ms = 0U;
static uint32_t s_lastTick100ms = 0U;
static uint32_t s_lastTick1000ms = 0U;

static bool s_initialized = false;

static void TIMER_TickIsr(void);
static void TIMER_SoftTimerIsr(void);
static bool TIMER_IsDue(uint32_t *pLastTick, uint32_t periodTicks);
static timer_slot_t *TIMER_FindSlot(TimerCallback_t cbfunc);
static void TIMER_SoftTimerDispatch(void);

/*!
 * @brief 判断周期任务是否到期。
 * @param[in,out] pLastTick   上次执行时刻（10ms tick），到期时更新为当前时刻
 * @param[in]     periodTicks 任务周期（10ms tick）
 * @return true=到期，可执行；false=未到期
 */
static bool TIMER_IsDue(uint32_t *pLastTick, uint32_t periodTicks)
{
    uint32_t nowTick = s_tick10ms;
    bool due = false;

    /* 无符号差值比较，支持时基计数回绕 */
    if ((nowTick - *pLastTick) >= periodTicks)
    {
        *pLastTick = nowTick;
        due = true;
    }

    return due;
}

/*!
 * @brief pTMR0 通道 0 中断服务程序：清标志并累加 10ms 时基。
 */
static void TIMER_TickIsr(void)
{
    if ((TIMER_PTMR_BASE->CH[TIMER_PTMR_CHANNEL].TFR & pTMR_CH_TFR_TIF_MASK) != 0U)
    {
        /* TIF 写 1 清除 */
        TIMER_PTMR_BASE->CH[TIMER_PTMR_CHANNEL].TFR = pTMR_CH_TFR_TIF_MASK;
        s_tick10ms++;
    }
}

/*!
 * @brief pTMR0 通道 1 中断服务程序：清标志并累加 1ms 软件定时器时基。
 * @note  仅做计数，不访问定时器池，保证 ISR 执行时间恒定。
 */
static void TIMER_SoftTimerIsr(void)
{
    if ((TIMER_PTMR_BASE->CH[TIMER_SOFT_CHANNEL].TFR & pTMR_CH_TFR_TIF_MASK) != 0U)
    {
        /* TIF 写 1 清除 */
        TIMER_PTMR_BASE->CH[TIMER_SOFT_CHANNEL].TFR = pTMR_CH_TFR_TIF_MASK;
        s_tick1ms++;
    }
}

/*!
 * @brief 按回调指针查找软件定时器槽位。
 * @param[in] cbfunc 回调指针，调用者保证非 NULL。
 * @return 匹配槽位指针；未找到返回 NULL。
 */
static timer_slot_t *TIMER_FindSlot(TimerCallback_t cbfunc)
{
    timer_slot_t *slot = NULL;
    uint8_t i;

    for (i = 0U; i < TIMER_SOFT_MAX; i++)
    {
        if (s_timerPool[i].cbfunc == cbfunc)
        {
            slot = &s_timerPool[i];
            break;
        }
    }

    return slot;
}

/*!
 * @brief 初始化 pTMR0 时基：通道 0 为 10ms 周期任务时基，
 *        通道 1 为 1ms 软件定时器时基。
 */
void TIMER_Init(void)
{
    uint32_t busClockHz = 0U;
    uint32_t tickCount = 0U;
    uint32_t softTickCount = 0U;
    uint8_t i;
    status_t status = STATUS_SUCCESS;

    s_initialized = false;
    s_softTimerReady = false;

    /* 重新初始化时先关闭两路中断并停止模块，避免配置期间进入 ISR */
    INT_SYS_DisableIRQ(TIMER_PTMR_IRQn);
    INT_SYS_DisableIRQ(TIMER_SOFT_IRQn);
    TIMER_PTMR_BASE->MCR &= (uint32_t)(~pTMR_MCR_EN_MASK);
    TIMER_PTMR_BASE->CH[TIMER_PTMR_CHANNEL].TCR = 0U;
    TIMER_PTMR_BASE->CH[TIMER_SOFT_CHANNEL].TCR = 0U;

    /* 清空软件定时器池：重新初始化会丢弃已注册的定时器 */
    for (i = 0U; i < TIMER_SOFT_MAX; i++)
    {
        s_timerPool[i].cbfunc    = NULL;
        s_timerPool[i].startMs   = 0U;
        s_timerPool[i].elapsedMs = 0U;
        s_timerPool[i].sequence  = 0U;
    }

    /* 打开 pTMR0 时钟门控。pTMR 使用固定 SLOW_BUS 总线时钟，
     * 无独立功能时钟源可选，故 SRCSEL 填 CLK_SRC_DISABLED。 */
    CLOCK_DRV_SetModuleClock(pTMR0_CLK, true, (uint32_t)CLK_SRC_DISABLED, (uint32_t)DIV_BY_1);

    /* 读取 pTMR0 实际输入时钟频率，换算 10ms / 1ms 计数值 */
    status = CLOCK_SYS_GetFreq(SLOW_BUS_CLK, &busClockHz);
    if ((status == STATUS_SUCCESS) && (busClockHz != 0U))
    {
        /* 10ms tick = f * 10ms，使用 64 位避免中间结果溢出 */
        tickCount = (uint32_t)(((uint64_t)busClockHz * (uint64_t)TIMER_TICK_PERIOD_MS) / 1000U);
        /* 1ms tick = f / 1000，四舍五入到最近整数个时钟 */
        softTickCount = (uint32_t)(((uint64_t)busClockHz + 500U) / 1000U);

        if ((tickCount != 0U) && (softTickCount != 0U))
        {
            /* 安装中断服务程序并设置优先级（向量表已由启动代码复制到 RAM） */
            INT_SYS_InstallHandler(TIMER_PTMR_IRQn, TIMER_TickIsr, NULL);
            INT_SYS_SetPriority(TIMER_PTMR_IRQn, TIMER_IRQ_PRIORITY);
            INT_SYS_ClearPending(TIMER_PTMR_IRQn);

            INT_SYS_InstallHandler(TIMER_SOFT_IRQn, TIMER_SoftTimerIsr, NULL);
            INT_SYS_SetPriority(TIMER_SOFT_IRQn, TIMER_IRQ_PRIORITY);
            INT_SYS_ClearPending(TIMER_SOFT_IRQn);

            /* 配置两路周期：从 TSV 递减到 0 自动重装，周期 = TSV 个输入时钟 */
            s_tick10ms = 0U;
            s_tick1ms  = 0U;
            s_lastTick10ms = 0U;
            s_lastTick20ms = 0U;
            s_lastTick100ms = 0U;
            s_lastTick1000ms = 0U;
            TIMER_PTMR_BASE->CH[TIMER_PTMR_CHANNEL].TSV = tickCount;
            TIMER_PTMR_BASE->CH[TIMER_PTMR_CHANNEL].TFR = pTMR_CH_TFR_TIF_MASK;
            TIMER_PTMR_BASE->CH[TIMER_SOFT_CHANNEL].TSV = softTickCount;
            TIMER_PTMR_BASE->CH[TIMER_SOFT_CHANNEL].TFR = pTMR_CH_TFR_TIF_MASK;

            /* 使能模块，再启动两路计数并打开通道中断 */
            TIMER_PTMR_BASE->MCR |= pTMR_MCR_EN_MASK;
            TIMER_PTMR_BASE->CH[TIMER_PTMR_CHANNEL].TCR =
                (pTMR_CH_TCR_TIE(1U) | pTMR_CH_TCR_TEN(1U));
            TIMER_PTMR_BASE->CH[TIMER_SOFT_CHANNEL].TCR =
                (pTMR_CH_TCR_TIE(1U) | pTMR_CH_TCR_TEN(1U));

            s_initialized = true;
            s_softTimerReady = true;
            INT_SYS_EnableIRQ(TIMER_PTMR_IRQn);
            INT_SYS_EnableIRQ(TIMER_SOFT_IRQn);
        }
    }
}

/*!
 * @brief 获取当前 10ms 系统时基计数。
 */
uint32_t TIMER_GetTick10ms(void)
{
    return s_tick10ms;
}

/*!
 * @brief 软件定时任务处理：主循环反复调用，到期后回调对应周期任务。
 * @note  各任务独立记录上次执行时刻，互不影响；单个任务耗时过长只会推迟
 *        后续任务，不会造成时基丢失。
 */
void TIMER_TaskProcess(void)
{
    if (s_initialized)
    {
        if (TIMER_IsDue(&s_lastTick10ms, TIMER_TASK_10MS_TICKS))
        {
            task_10ms();
        }

        if (TIMER_IsDue(&s_lastTick20ms, TIMER_TASK_20MS_TICKS))
        {
            task_20ms();
        }

        if (TIMER_IsDue(&s_lastTick100ms, TIMER_TASK_100MS_TICKS))
        {
            task_100ms();
        }

        if (TIMER_IsDue(&s_lastTick1000ms, TIMER_TASK_1000MS_TICKS))
        {
            task_1000ms();
        }
    }

    /* 派发已到时的软件定时器回调 */
    TIMER_SoftTimerDispatch();
}

/* ---------------------------- 软件定时器接口 ---------------------------- */

/*!
 * @brief 注册或重启一个一次性软件定时器。
 */
bool Set_Timer(TimerCallback_t cbfunc, uint32_t elapsed_ms)
{
    timer_slot_t *slot = NULL;
    uint8_t i;
    bool success = false;

    if ((cbfunc != NULL) && (s_softTimerReady))
    {
        /* 以回调指针为键：已注册则重新计时，否则申请空闲槽位 */
        slot = TIMER_FindSlot(cbfunc);
        if (slot == NULL)
        {
            for (i = 0U; i < TIMER_SOFT_MAX; i++)
            {
                if (s_timerPool[i].cbfunc == NULL)
                {
                    slot = &s_timerPool[i];
                    break;
                }
            }
        }

        /* slot 为 NULL 表示定时器池已满，success 保持 false */
        if (slot != NULL)
        {
            /* 记录启动时刻与定时长度；序号用于识别回调内的重新注册 */
            slot->cbfunc    = cbfunc;
            slot->startMs   = s_tick1ms;
            slot->elapsedMs = elapsed_ms;
            slot->sequence++;
            success = true;
        }
    }

    return success;
}

/*!
 * @brief 查询软件定时器是否到时。
 */
uint8_t GetTimerElapsed(TimerCallback_t cbfunc)
{
    const timer_slot_t *slot;
    uint32_t nowMs;
    uint8_t result = TIMER_NOT_ELAPSED;

    if ((cbfunc != NULL) && (s_softTimerReady))
    {
        /* 未注册或已释放时保持 TIMER_NOT_ELAPSED */
        slot = TIMER_FindSlot(cbfunc);
        if (slot != NULL)
        {
            nowMs = s_tick1ms;
            /* 无符号差值比较，天然兼容 32 位毫秒时基回绕 */
            if ((uint32_t)(nowMs - slot->startMs) >= slot->elapsedMs)
            {
                result = TIMER_ELAPSED;
            }
        }
    }

    return result;
}

/*!
 * @brief 清除软件定时器的计时数据并释放槽位。
 */
void Kill_Timer(TimerCallback_t cbfunc)
{
    timer_slot_t *slot;

    if ((cbfunc != NULL) && (s_softTimerReady))
    {
        slot = TIMER_FindSlot(cbfunc);
        if (slot != NULL)
        {
            /* 硬件 CH1 为共享 1ms 时基，其 TIF 由 ISR 清除，此处不做硬件操作；
             * 仅清除本定时器的软件计时数据与回调指针。重复调用安全。
             * 保留 sequence，供派发逻辑识别“回调内 Kill 后重新 Set”的场景。 */
            slot->cbfunc    = NULL;
            slot->startMs   = 0U;
            slot->elapsedMs = 0U;
        }
    }
}

/*!
 * @brief 软件定时器到期派发：单次调用最多处理 TIMER_SOFT_MAX 个回调，
 *        保证主循环负载有界，不会因回调内重新定时导致死循环。
 * @note  回调在主循环上下文执行；执行前记录序号，若回调内重新 Set_Timer
 *        或 Kill_Timer，则不再清除，保证重装后的新定时不被误删。
 */
static void TIMER_SoftTimerDispatch(void)
{
    uint8_t i;
    timer_slot_t *slot;
    TimerCallback_t cbfunc;
    uint32_t sequence;

    if (s_softTimerReady)
    {
        for (i = 0U; i < TIMER_SOFT_MAX; i++)
        {
            slot = &s_timerPool[i];
            cbfunc = slot->cbfunc;

            if ((cbfunc == NULL) || (GetTimerElapsed(cbfunc) != TIMER_ELAPSED))
            {
                continue;
            }

            sequence = slot->sequence;

            /* 到时回调（允许回调内安全地重新 Set_Timer / Kill_Timer） */
            cbfunc();

            /* 回调未重装且未清除时，释放槽位：一次性定时器语义 */
            if ((slot->cbfunc == cbfunc) && (slot->sequence == sequence))
            {
                Kill_Timer(cbfunc);
            }
        }
    }
}


