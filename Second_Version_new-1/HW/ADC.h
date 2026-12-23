/*
 * ADC.h
 * 三路 ADC 采集驱动接口（按需单通道采集）
 *
 * 平台：YTM32B1MC0 (Cortex-M33)，片上 ADC0，12bit
 *
 * 通道与引脚对应关系（依据控制板原理图 + board/pin_mux.c）：
 *   EXT3  PTA7  BAT_AD  -> 12V 电源电压（经 R1=649k / R3=64.9k 分压，分压比 11）
 *   EXT8  PTC0  M1_STL  -> DRV8434_M1 的 TRQ_CNT/STL_TH 模拟输出（引脚15）
 *   EXT9  PTC1  M2_STL  -> DRV8434_M2 的 TRQ_CNT/STL_TH 模拟输出（引脚15）
 *
 * 物理量换算：
 *   1) 码值 -> 引脚电压：Vpin(mV) = raw * VREF(mV) / 4096，VREFH = VDDA = 5.0V
 *   2) BAT_AD -> 12V 电源电压：V12V(mV) = Vpin(mV) * (R1 + R3) / R3 = Vpin(mV) * 11
 *   3) M1/M2_STL -> TRQ_CNT 扭矩计数电压，数据手册量程 0.2V ~ 2.3V；
 *      同时给出 0.1% 分辨率的归一化负载指示 (0~1000)。
 *
 * 设计说明：
 *   - 三路电压各自提供独立采集函数，外部可随时单独调用，互不依赖；
 *   - 每个函数内部完成：单通道转换 -> 滑动平均滤波 -> 物理量换算；
 *   - 硬件等待带超时保护，采集失败返回 0，不会阻塞调用者；
 *   - 各通道滤波器独立，首次使用按已采集样本数取平均，避免上电爬坡。
 *
 * 说明：M1_STL / M2_STL 网络名虽含 STL，但实际连到 DRV8434A 的引脚15
 *       (TRQ_CNT/STL_TH) 模拟输出，而非引脚14 (STL_REP 开漏数字输出)；
 *       引脚14 已接至 M1_REQ / M2_REQ 作为 GPIO 中断输入。
 */
#ifndef __ADC_H__
#define __ADC_H__

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ADC 外设实例 */
#define ADC_INSTANCE            0U

/* 采集通道数（与 board/adc_config.c 中 adc_config0.sequenceConfig 保持一致） */
#define ADC_CHANNEL_NUM         3U

/* 通道在采样序列中的下标（顺序 = adc_config0.channels[]） */
typedef enum
{
    ADC_CH_BAT   = 0U,   /* EXT3 / PTA7 / BAT_AD   */
    ADC_CH_M1STL = 1U,   /* EXT8 / PTC0 / M1_STL   */
    ADC_CH_M2STL = 2U,   /* EXT9 / PTC1 / M2_STL   */
} adc_channel_t;

/* ----------------------- 换算参数（可根据硬件调整） ----------------------- */

/* ADC 基准电压：VREFH 与 VDDA 相连，为 5.0V（原理图 MCU 引脚9） */
#define ADC_VREF_MV             5000U
/* ADC 分辨率：12bit 满量程码值 */
#define ADC_FULL_SCALE          4096U

/* 12V 分压网络（PTA7 / BAT_AD）：
 *   12V -> R1(649k) -> BAT_AD -> R3(64.9k) -> GND
 *   V12V = V_BAT_AD * (R1 + R3) / R3 = V_BAT_AD * 713.9k / 64.9k = V_BAT_AD * 11
 */
#define ADC_BAT_RTOP_OHM        649000U   /* R1 = 649k  */
#define ADC_BAT_RBOT_OHM         64900U   /* R3 = 64.9k */
#define ADC_BAT_DIV_NUM         (ADC_BAT_RTOP_OHM + ADC_BAT_RBOT_OHM)  /* 713900 */
#define ADC_BAT_DIV_DEN         (ADC_BAT_RBOT_OHM)                     /*  64900 */

/* DRV8434A TRQ_CNT/STL_TH 输出电压量程（数据手册，扭矩计数模式 STL_MODE=0）：
 *   VO1 = 0.2V (低)，VO2 = 2.3V (高)，12bit DAC 输出
 */
#define ADC_TRQ_LOW_MV          200U
#define ADC_TRQ_HIGH_MV         2300U

/* 软件滤波深度（滑动平均窗口大小） */
#define ADC_FILTER_DEPTH        16U

/* ----------------------------- 结果数据结构 ----------------------------- */

typedef struct
{
    uint16_t raw[ADC_CHANNEL_NUM];  /* 滤波后的原始码值 [BAT, M1_STL, M2_STL] */
    uint16_t bat_ad_mv;             /* PTA7 引脚电压（分压后），单位 mV      */
    uint16_t bat_mv;                /* 还原后的 12V 电源电压，单位 mV        */
    uint16_t m1_stl_mv;             /* M1 TRQ_CNT 电压（PTC0），单位 mV     */
    uint16_t m2_stl_mv;             /* M2 TRQ_CNT 电压（PTC1），单位 mV     */
    uint16_t m1_load_x10;           /* M1 归一化负载，0~1000（分辨率 0.1%） */
    uint16_t m2_load_x10;           /* M2 归一化负载，0~1000（分辨率 0.1%） */
} adc_sample_t;

extern adc_sample_t adcMV;
#define    padcMV    ((adc_sample_t *)&adcMV)

/* ------------------------------- 接口函数 ------------------------------- */

/*!
 * @brief 初始化 ADC0：复位、应用 adc_config0、使能、清空各通道滤波器。
 *        需在 CLOCK_SYS_UpdateConfiguration() 与 PINS_DRV_Init() 之后调用。
 */
void ADC_Init(void);

/*!
 * @brief 采集一次电池（12V 电源）电压。
 *
 * 内部流程：BAT_AD 单通道转换 -> 滑动平均滤波 -> 分压比还原 12V 电压。
 * 可在任意任务/主循环中随时调用，与另外两路采集互不依赖。
 *
 * @return 还原后的 12V 电源电压，单位 mV；采集失败返回 1。
 */
uint8_t ADC_ReadBatteryVoltage(void);

/*!
 * @brief 采集一次 M1_STL（PTC0 / TRQ_CNT）引脚电压。
 * @return M1_STL 引脚电压，单位 mV；采集失败返回 1。
 */
uint8_t ADC_ReadM1StlVoltage(void);

/*!
 * @brief 采集一次 M2_STL（PTC1 / TRQ_CNT）引脚电压。
 * @return M2_STL 引脚电压，单位 mV；采集失败返回 1。
 */
uint8_t ADC_ReadM2StlVoltage(void);

/*!
 * @brief 便捷接口：依次采集三路电压并刷新内部缓存。
 *        等价于依次调用 ADC_ReadBatteryVoltage / ADC_ReadM1StlVoltage /
 *        ADC_ReadM2StlVoltage；单路失败不影响其余通道采集。
 */
uint8_t ADC_AllSample(void);


/*!
 * @brief 获取最近一次采集结果（只读指针）。
 * @return 指向内部 adc_sample_t 的常量指针。
 */
const adc_sample_t *ADC_GetSample(void);


#ifdef __cplusplus
}
#endif

#endif /* __ADC_H__ */
