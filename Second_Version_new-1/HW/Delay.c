/*
 * Delay.c
 * 高精度延时程序实现（基于 DWT CYCCNT 周期计数器）
 *
 * 实现原理：
 *   Cortex-M33 内核的 DWT 单元提供一个 32 位周期计数器 CYCCNT，它随 CPU 内核
 *   时钟每个周期自动 +1。延时即换算成目标周期数后，反复读取 CYCCNT 差值等待：
 *
 *       实际延时 = (结束周期 - 起始周期) / 内核时钟频率
 *
 *   该计数器由硬件计时，与中断执行无关，因此延时期间即使响应高优先级中断，
 *   也不会像普通软件空循环那样被拉长或产生累积误差，精度可到单个 CPU 周期
 *   （内核时钟 80MHz 时约 12.5ns）。
 *
 * 说明：
 *   1) 内核时钟频率取自 SystemCoreClock，它在 Board_Init() 的
 *      CLOCK_SYS_UpdateConfiguration() 中已被刷新为真实频率，因此换算准确；
 *   2) CYCCNT 为 32 位，约 53.7s（80MHz 下）回绕一次，等待采用无符号回绕减法
 *      判断差值，回绕不影响结果；超长延时按不超过 32 位计数上限分段等待；
 *   3) 本模块不使用 SysTick，与 SDK OSIF 的 SysTick 节拍互不冲突。
 */
#include "Delay.h"
#include "device_registers.h"   /* 提供 YTM32B1MC0.h / core_cm33.h / SystemCoreClock */

/* 内核时钟频率换算系数（在 DELAY_Init 中依据 SystemCoreClock 计算并缓存） */
static uint32_t s_ticksPerUs;   /* 每 1us 对应的 CPU 周期数 */
static uint32_t s_ticksPerMs;   /* 每 1ms 对应的 CPU 周期数 */
static uint32_t s_maxUsChunk;   /* 单次等待最大 us 数（保证乘法不溢出 32 位） */
static uint32_t s_maxMsChunk;   /* 单次等待最大 ms 数 */

/*!
 * @brief 使能 DWT 周期计数器并缓存时钟换算系数。
 *        可重复调用；由 DELAY_Init() 显式调用或在首次延时中自动触发。
 */
static void DELAY_InitInternal(void)
{
    uint32_t coreFreq = SystemCoreClock;

    /* 使能调试组件的访问权限，并启动周期计数器 */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;

    /* 计算换算系数；coreFreq 为 0 或过小时兜底为 1，避免除零/死循环 */
    if (coreFreq < 1000U)
    {
        coreFreq = 1000U;
    }
    s_ticksPerUs = coreFreq / 1000000U;
    if (s_ticksPerUs == 0U)
    {
        s_ticksPerUs = 1U;
    }
    s_ticksPerMs = coreFreq / 1000U;

    /* 保证 "次数 * 每单位周期数" 不超过 32 位无符号上限 */
    s_maxUsChunk = 0xFFFFFFFFU / s_ticksPerUs;
    s_maxMsChunk = 0xFFFFFFFFU / s_ticksPerMs;
}

/*!
 * @brief 等待指定的 CPU 周期数（不超过单次分段上限）。
 * @param cycles 目标周期数，必须 <= 0xFFFFFFFF。
 */
static void DELAY_WaitCycles(uint32_t cycles)
{
    uint32_t start = DWT->CYCCNT;

    /* 无符号回绕减法：CYCCNT 32 位回绕后差值依然正确 */
    while ((DWT->CYCCNT - start) < cycles)
    {
        /* 等待硬件周期计数器到达目标值 */
    }
}

void DELAY_Init(void)
{
    DELAY_InitInternal();
}

void DELAY_Us(uint32_t us)
{
    if (us == 0U)
    {
        return;
    }

    /* 首次使用未初始化时自动初始化（内核时钟须已完成配置） */
    if (s_ticksPerUs == 0U)
    {
        DELAY_InitInternal();
    }

    while (us > s_maxUsChunk)
    {
        DELAY_WaitCycles(s_maxUsChunk * s_ticksPerUs);
        us -= s_maxUsChunk;
    }
    DELAY_WaitCycles(us * s_ticksPerUs);
}

void DELAY_Ms(uint32_t ms)
{
    if (ms == 0U)
    {
        return;
    }

    if (s_ticksPerMs == 0U)
    {
        DELAY_InitInternal();
    }

    while (ms > s_maxMsChunk)
    {
        DELAY_WaitCycles(s_maxMsChunk * s_ticksPerMs);
        ms -= s_maxMsChunk;
    }
    DELAY_WaitCycles(ms * s_ticksPerMs);
}
