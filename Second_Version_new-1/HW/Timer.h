/* Timer.h
 * 基于 pTMR 的系统软件定时器接口
 *
 * 时间基准：
 *   pTMR0 通道 0：10ms 硬件周期中断，驱动 task_10ms/20ms/100ms/1000ms；
 *   pTMR0 通道 1：1ms 硬件周期中断，驱动 Set_Timer() 一次性软件定时器；
 *   两路中断只累加各自时基计数，主循环调用 TIMER_TaskProcess() 完成派发。
 *
 * 约束：
 *   1) 三个接口与回调派发均运行在主循环上下文，禁止在中断内调用；
 *   2) 回调应短小非阻塞；回调内可安全地重新 Set_Timer() 或 Kill_Timer()；
 *   3) 同时注册的不同回调最多 TIMER_SOFT_MAX 个，池满时 Set_Timer() 返回 false；
 *   4) elapsed_ms 为 0 表示下一次派发即到期；单次最长约 49.7 天（32 位毫秒）；
 *   5) 定时精度为 1ms 时基加主循环派发延迟，全局中断长时间关闭会丢失时基。
*/
#ifndef __TIMER_H__
#define __TIMER_H__

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 软件定时器回调函数类型 */
typedef void (*TimerCallback_t)(void);

/* 系统硬件时基周期（单位：ms） */
#define TIMER_TICK_PERIOD_MS        (10U)

/* 各周期任务对应的时基 tick 数 */
#define TIMER_TASK_10MS_TICKS       (1U)
#define TIMER_TASK_20MS_TICKS       (2U)
#define TIMER_TASK_100MS_TICKS      (10U)
#define TIMER_TASK_1000MS_TICKS     (100U)

/* pTMR0 通道 0 作为系统周期任务时基 */
#define TIMER_PTMR_BASE             (pTMR0)
#define TIMER_PTMR_CHANNEL          (0U)
#define TIMER_PTMR_IRQn             (pTMR0_Ch0_IRQn)

/* pTMR0 通道 1 作为软件定时器 1ms 时基 */
#define TIMER_SOFT_CHANNEL          (1U)
#define TIMER_SOFT_IRQn             (pTMR0_Ch1_IRQn)

/* 时基中断优先级：高于普通外设，低于电机脉冲等硬实时中断 */
#define TIMER_IRQ_PRIORITY          (1U)

/* 软件定时器最大并发数（固定静态池，无动态内存分配） */
#define TIMER_SOFT_MAX              (8U)

/* GetTimerElapsed() 返回值 */
#define TIMER_ELAPSED               (0U)   /* 已到时 */
#define TIMER_NOT_ELAPSED           (1U)   /* 未到时或未注册 */

/*!
 * @brief 初始化 pTMR0 时基：通道 0 为 10ms 周期任务时基，
 *        通道 1 为 1ms 软件定时器时基。
 * @note  须在 CLOCK_SYS_Init / CLOCK_SYS_UpdateConfiguration 之后调用；
 *        重复调用会重启两路时基、清零计数并丢弃已注册的软件定时器。
 *        总线时钟读取失败时时基保持停止，Set_Timer() 返回 false。
 */
void TIMER_Init(void);

/*!
 * @brief 获取当前 10ms 系统时基计数。
 * @return 10ms 计数，上电后从 0 开始，32 位自然回绕。
 * @note  Cortex-M 对 32 位对齐变量读写是原子的，可在主循环直接读取。
 */
uint32_t TIMER_GetTick10ms(void);

/*!
 * @brief 软件定时任务处理：主循环反复调用。
 *        内部判断各周期是否到期，到期后回调对应的 task_xxx()；
 *        同时派发已到时的软件定时器回调（Set_Timer 注册）。
 */
void TIMER_TaskProcess(void);

/*!
 * @brief 注册或重启一个一次性软件定时器。
 * @param[in] cbfunc     到时回调函数，不能为 NULL。
 * @param[in] elapsed_ms 定时时长（ms），0 表示下一次派发即到期。
 * @return true=注册成功；false=参数非法、模块未初始化或定时器池已满。
 */
bool Set_Timer(TimerCallback_t cbfunc, uint32_t elapsed_ms);

/*!
 * @brief 查询软件定时器是否到时。
 * @param[in] cbfunc 已注册的回调函数。
 * @return TIMER_ELAPSED(0)=已到时；TIMER_NOT_ELAPSED(1)=未到时或未注册。
 * @note 32 位毫秒时基回绕不影响判断；需在主循环上下文调用。
 */
uint8_t GetTimerElapsed(TimerCallback_t cbfunc);

/*!
 * @brief 清除软件定时器的计时数据并释放槽位。
 * @param[in] cbfunc 已注册的回调函数。
 * @note 幂等操作：未注册或已释放时直接返回；可在回调内安全调用。
 *       框架在回调执行后自动调用；若回调内重新 Set_Timer 则保留新定时。
 */
void Kill_Timer(TimerCallback_t cbfunc);

/* 周期回调：由应用层实现（当前工程在 SYS/main.c 中定义） */
void task_10ms(void);
void task_20ms(void);
void task_100ms(void);
void task_1000ms(void);

#ifdef __cplusplus
}
#endif

#endif /* __TIMER_H__ */
