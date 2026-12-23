/*
 * Delay.h
 * 高精度延时程序接口
 *
 * 平台：YTM32B1MC0 (Cortex-M33)
 *
 * 设计说明：
 *   1) 基于内核 DWT 单元的 CYCCNT 周期计数器作为时基，计数频率与 CPU 内核
 *      时钟一致（主频 80MHz 时分辨率约 12.5ns），可实现高精度 us/ms 延时；
 *   2) 不占用、不修改 SysTick，与 SDK OSIF 的 SysTick 系统节拍互不干扰；
 *   3) 阻塞式延时，延时期间可正常响应中断，且中断不会导致时间漂移或累积误差；
 *   4) 使用前须在系统时钟配置完成（Board_Init 中 CLOCK_SYS_UpdateConfiguration
 *      执行之后）调用一次 DELAY_Init()；模块内部也会在首次调用时自动初始化，
 *      因此即便忘记显式调用也能正常工作。
 */
#ifndef __DELAY_H__
#define __DELAY_H__

#include <stdint.h>

/*!
 * @brief 初始化延时模块：使能 DWT 周期计数器，并缓存内核时钟频率换算系数。
 *        建议在 Board_Init() 时钟初始化完成之后调用；可重复调用，幂等。
 */
void DELAY_Init(void);

/*!
 * @brief 高精度微秒级阻塞延时。
 * @param us 延时时间，单位 us，范围 [0, 0xFFFFFFFF]。
 *        任意数值自动分段等待，32 位周期计数回绕由无符号减法处理，无溢出风险。
 */
void DELAY_Us(uint32_t us);

/*!
 * @brief 高精度毫秒级阻塞延时。
 * @param ms 延时时间，单位 ms，范围 [0, 0xFFFFFFFF]。
 *        同样基于周期计数器计量，不受中断影响。
 */
void DELAY_Ms(uint32_t ms);

#endif /* __DELAY_H__ */
