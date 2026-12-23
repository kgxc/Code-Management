/*
 * ADC.c
 * 三路 ADC 采集驱动实现（PTA7 / PTC0 / PTC1）
 *

 * 对外接口：
 *   ADC_ReadBatteryVoltage() -> 采集 12V 电源电压
 *   ADC_ReadM1StlVoltage()   -> 采集 M1_STL(TRQ_CNT) 引脚电压
 *   ADC_ReadM2StlVoltage()   -> 采集 M2_STL(TRQ_CNT) 引脚电压
 *
 * 实现方式：每次调用把 ADC 序列重配为单通道 STEP 模式，触发一次转换、
 *           等待 EOC（带超时）、读取 FIFO，再经各通道独立的滑动平均
 *           滤波器与整数换算得到物理量。三路采集互不依赖，可随时调用。
 *
 * 全部使用整数运算，避免引入浮点库；结果以 mV / 0.1% 为单位。
 */
#include "ADC.h"
#include "adc_config.h"   /* adc_config0（board/adc_config.c） */

/* ----------------------------- 内部常量 ----------------------------- */

/* 转换完成轮询超时（循环次数）：按当前 ADC 时钟配置，一次转换远小于该值，
 * 仅用于在硬件异常时避免死等。 */
#define ADC_CONV_TIMEOUT_LOOPS  100000UL

/* ----------------------------- 内部状态 ----------------------------- */

/* 每通道独立的滑动平均滤波器 */
typedef struct
{
    uint16_t buf[ADC_FILTER_DEPTH];  /* 环形缓冲区 */
    uint32_t sum;                    /* 有效样本累加和 */
    uint8_t  idx;                    /* 环形写指针（窗口填满后有效） */
    uint8_t  count;                  /* 已采集样本数，最大 ADC_FILTER_DEPTH */
} adc_filter_t;

static adc_filter_t s_filter[ADC_CHANNEL_NUM];
static adc_sample_t s_result;       /* 最近一次采集结果（供 Get 接口读取） */
static bool         s_initialized;  /* 初始化完成标志 */

/* 采集通道下标 -> ADC 硬件输入通道 */
static const adc_inputchannel_t s_hw_channel[ADC_CHANNEL_NUM] =
{
    ADC_INPUTCHAN_EXT3,   /* ADC_CH_BAT   / PTA7 */
    ADC_INPUTCHAN_EXT8,   /* ADC_CH_M1STL / PTC0 */
    ADC_INPUTCHAN_EXT9,   /* ADC_CH_M2STL / PTC1 */
};

/* 单通道 STEP 序列模板（其余成员显式初始化，避免未定义值写入寄存器） */
static const adc_sequence_config_t s_single_channel_seq =
{
    .channels         = { ADC_INPUTCHAN_EXT3 },
    .totalChannels    = 1U,
    .sequenceMode     = ADC_CONV_STEP,
    .sequenceIntEnable = false,
    .convIntEnable    = false,
    .ovrunIntEnable   = false,
    .sampIntEnable    = false,
    .readyIntEnable   = false,
};

/* --------------------------- 内部辅助函数 --------------------------- */

/*!
 * @brief 无符号除法并四舍五入（四舍五入到最近整数）。
 * @param[in] num 被除数。
 * @param[in] den 除数，必须非 0。
 * @return 四舍五入后的商；结果超出 uint16_t 范围时按实现截断。
 * @note  调用者需保证 num + den/2 不溢出 uint32_t。
 */
static uint16_t ADC_DivRoundU32(uint32_t num, uint32_t den)
{
    return (uint16_t)((num + (den / 2U)) / den);
}

/*!
 * @brief 原始码值 -> 引脚电压（mV），四舍五入。
 */
static uint16_t ADC_RawToPinMV(uint16_t raw)
{
    return ADC_DivRoundU32((uint32_t)raw * ADC_VREF_MV, ADC_FULL_SCALE);
}

/*!
 * @brief BAT_AD 引脚电压 -> 12V 电源电压（mV），四舍五入。
 */
static uint16_t ADC_PinToBatteryMV(uint16_t pin_mv)
{
    return ADC_DivRoundU32((uint32_t)pin_mv * ADC_BAT_DIV_NUM, ADC_BAT_DIV_DEN);
}

/*!
 * @brief 由 TRQ_CNT 引脚电压换算归一化负载（0~1000，分辨率 0.1%）。
 */
static uint16_t ADC_TrqVoltToLoadX10(uint16_t mv)
{
    uint32_t load;

    if (mv <= ADC_TRQ_LOW_MV)
    {
        load = 0U;
    }
    else if (mv >= ADC_TRQ_HIGH_MV)
    {
        load = 1000U;
    }
    else
    {
        load = ((uint32_t)(mv - ADC_TRQ_LOW_MV) * 1000U) /
               (uint32_t)(ADC_TRQ_HIGH_MV - ADC_TRQ_LOW_MV);
    }
    return (uint16_t)load;
}

/*!
 * @brief 将一个新样本推入指定通道的滑动平均滤波器。
 *
 * 窗口未填满时按已采集样本数取平均，避免上电时因缓冲区初值 0 造成读数
 * 从 0 缓慢爬升；窗口填满后按 ADC_FILTER_DEPTH 定长滑动平均。
 *
 * @param[in,out] filter 通道滤波器状态。
 * @param[in]     raw    新采集的原始码值。
 * @return 滤波后的原始码值。
 */
static uint16_t ADC_FilterUpdate(adc_filter_t *filter, uint16_t raw)
{
    uint32_t divisor;

    if (filter->count < (uint8_t)ADC_FILTER_DEPTH)
    {
        filter->buf[filter->count] = raw;
        filter->sum += (uint32_t)raw;
        filter->count++;
        divisor = (uint32_t)filter->count;
    }
    else
    {
        filter->sum -= (uint32_t)filter->buf[filter->idx];
        filter->buf[filter->idx] = raw;
        filter->sum += (uint32_t)raw;
        filter->idx++;
        if (filter->idx >= (uint8_t)ADC_FILTER_DEPTH)
        {
            filter->idx = 0U;
        }
        divisor = (uint32_t)ADC_FILTER_DEPTH;
    }

    return (uint16_t)(filter->sum / divisor);
}

/*!
 * @brief 对指定通道执行一次单通道转换，并做滑动平均滤波。
 *
 * 每次调用都把序列重配为“仅该通道 + STEP 模式”，因此三路采集彼此独立，
 * 外部可随时单独读取任意一路。
 *
 * @param[in]  ch  采集通道下标。
 * @param[out] raw 输出滤波后的原始码值。
 * @return true 成功；false 参数非法、未初始化或转换超时。
 */
static bool ADC_ReadFilteredRaw(adc_channel_t ch, uint16_t *raw)
{
    uint8_t ret = 0;
    adc_sequence_config_t sequence;
    uint32_t timeout;

    if ((raw == NULL) || (ch >= ADC_CHANNEL_NUM) || (!s_initialized))
    {
        ret = 1;
    }

    /* 重配为单通道 STEP 序列（驱动内部会先停止正在进行的转换） */
    sequence = s_single_channel_seq;
    sequence.channels[0] = s_hw_channel[ch];
    ADC_DRV_ConfigSequence(ADC_INSTANCE, &sequence);

    /* 清 EOC 后触发一次转换，轮询等待完成（带超时） */
    ADC_DRV_ClearEocFlagCmd(ADC_INSTANCE);
    ADC_DRV_Start(ADC_INSTANCE);

    timeout = ADC_CONV_TIMEOUT_LOOPS;
    while (ADC_DRV_GetConvCompleteFlag(ADC_INSTANCE) == false)
    {
        if (timeout == 0U)
        {
            ADC_DRV_Stop(ADC_INSTANCE);
            ret = 1;
        }
        timeout--;
    }

    *raw = ADC_FilterUpdate(&s_filter[ch], ADC_DRV_ReadFIFO(ADC_INSTANCE));
    return ret;
}

/* ------------------------------ 对外接口 ------------------------------ */

void ADC_Init(void)
{
    uint8_t ch;
    uint8_t i;

    s_initialized = false;

    /* 复位并清掉可能残留的标志 */
    ADC_DRV_Reset(ADC_INSTANCE);
    ADC_DRV_ClearEocFlagCmd(ADC_INSTANCE);
    ADC_DRV_ClearEoseqFlagCmd(ADC_INSTANCE);

    /* 应用 board/adc_config.c 生成的配置（时钟/采样/触发/12bit/右对齐） */
    (void)ADC_DRV_ConfigConverter(ADC_INSTANCE, &adc_config0);

    /* 使能 ADC */
    ADC_DRV_Enable(ADC_INSTANCE);

    /* 清空滤波器与结果缓存 */
    for (ch = 0U; ch < ADC_CHANNEL_NUM; ch++)
    {
        s_filter[ch].sum   = 0U;
        s_filter[ch].idx   = 0U;
        s_filter[ch].count = 0U;
        for (i = 0U; i < ADC_FILTER_DEPTH; i++)
        {
            s_filter[ch].buf[i] = 0U;
        }
        s_result.raw[ch] = 0U;
    }
    s_result.bat_ad_mv    = 0U;
    s_result.bat_mv       = 0U;
    s_result.m1_stl_mv    = 0U;
    s_result.m2_stl_mv    = 0U;
    s_result.m1_load_x10  = 0U;
    s_result.m2_load_x10  = 0U;

    s_initialized = true;
}

uint8_t ADC_ReadBatteryVoltage(void)
{
    uint16_t raw;
    uint8_t ret = 0;

    if (ADC_ReadFilteredRaw(ADC_CH_BAT, &raw))
    {
        ret = 1;
    }

    padcMV->bat_mv = ADC_PinToBatteryMV(ADC_RawToPinMV(raw));;
    /* 引脚电压 -> 还原 12V 电源电压 */
    return ret;
}

uint8_t ADC_ReadM1StlVoltage(void)
{
    uint16_t raw;
    uint8_t ret = 0;

    if (ADC_ReadFilteredRaw(ADC_CH_M1STL, &raw))
    {
        ret = 1;
    }
    padcMV->m1_stl_mv = ADC_RawToPinMV(raw);
    return ret;
}

uint8_t ADC_ReadM2StlVoltage(void)
{
    uint16_t raw;
    uint8_t ret = 0;

    if (ADC_ReadFilteredRaw(ADC_CH_M2STL, &raw))
    {
        ret = 1;
    }
    padcMV->m2_stl_mv = ADC_RawToPinMV(raw);
    return ret;
}

uint8_t ADC_AllSample(void)
{
    uint8_t ret = 0;
    ret = ADC_ReadBatteryVoltage();
    ret |= ADC_ReadM1StlVoltage();
    ret |= ADC_ReadM2StlVoltage();
    return ret;
}

const adc_sample_t *ADC_GetSample(void)
{
    return &s_result;
}


