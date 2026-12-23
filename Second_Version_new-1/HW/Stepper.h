#ifndef __STEPPER_H__
#define __STEPPER_H__

#include <stdint.h>
#include <stdbool.h>
#include "sdk_project_config.h"
#include "DRV8434.h"


#ifdef __cplusplus
extern "C" {
#endif

/* eTMR0 实例号 */
#define STEPPER_ETMR_INSTANCE    (0U)
#define STEPPER_CH_M1            (1U)     /* PTB13 */
#define STEPPER_CH_M2            (0U)     /* PTD15 */

#define STEPPER_DUTY_50PCT       (0x4000U)
/* 固定分频 1/128：10~1000Hz 范围内 MOD 不溢出，运行中改频无需切换预分频 */
#define STEPPER_PRESCALER_DIV    (128U)
/* MOD 为 16 位 */
#define STEPPER_MOD_MAX          (0xFFFFU)

#define STEPPER_FREQ_MIN_HZ        (10U)
#define STEPPER_FREQ_MAX_HZ        (10000U)
#define STEPPER_DEFAULT_FREQ_HZ    (200U)

/* 变频率（chanfreq=1）输出：先由起始频率线性升至峰值，再线性降回起始频率 */
#define STEPPER_RAMP_START_FREQ_HZ (200U)
#define STEPPER_RAMP_PEAK_FREQ_HZ  (400U)

#define    Stepper_M1_Dir(x)    PINS_DRV_WritePin(DRV8434_M1_DIR_GPIO, DRV8434_M1_DIR_PIN, x)
#define    Stepper_M2_Dir(x)    PINS_DRV_WritePin(DRV8434_M2_DIR_GPIO, DRV8434_M2_DIR_PIN, x)


/* 电机编号 */
typedef enum
{
    STEPPER_M1 = 0,          /* PTB13  eTMR0_CH1 */
    STEPPER_M2 = 1,          /* PTD15  eTMR0_CH0 */
    STEPPER_MOTOR_NUM        
} stepper_motor_t;

typedef enum
{  
    FORWARD  = 0,     //对于电机逆时针转
    REVERSE = 1       //对于电机顺时针转
} stepper_dir_t;


/* 接口返回值 */
typedef enum
{
    STEPPER_STATUS_OK = 0,       /* 成功 */
    STEPPER_STATUS_PARAM,        /* 参数非法（电机编号 / 方向 / 频率越界） */
    STEPPER_STATUS_BUSY,         /* 电机运行中或频率切换被拒绝 */
    STEPPER_STATUS_NOT_INIT      /* 未初始化（eTMR0 尚未初始化） */
} stepper_status_t;


typedef enum
{
    STEPPER_STATE_IDLE = 0,      /* 空闲，通道被 CHMASK 强制为低 */
    STEPPER_STATE_STARTING,      /* 已请求启动，等待下一个周期边界放开通道 */
    STEPPER_STATE_RUNNING        /* 正在输出脉冲，每个周期递减 remaining */
} stepper_state_t;               //电机运行状态
 

/* 单电机运行时状态 */
typedef struct
{
    volatile stepper_state_t state;
    volatile uint32_t        remaining;   /* 剩余脉冲数 */
    volatile uint32_t        total;       /* 本次启动请求的脉冲总数（变频率规划用） */
    volatile uint8_t         continuous;  /* 1=连续输出，直到 Stepper_Stop */
    volatile uint8_t         stopReq;     /* 请求在周期边界停止 */
    volatile uint8_t         chanFreq;    /* 1=输出过程中按脉冲数升/降频，0=固定频率 */
} stepper_runtime_t;
extern stepper_runtime_t motor[2];
#define    pMotor(x)   ((stepper_runtime_t *)&motor[x])

/* 通道号与 CHMASK 位图（下标为 stepper_motor_t） */
static const uint8_t s_channel[STEPPER_MOTOR_NUM] =
{
    (uint8_t)STEPPER_CH_M1,
    (uint8_t)STEPPER_CH_M2
};

static const uint8_t s_chMask[STEPPER_MOTOR_NUM] =
{
    (uint8_t)(1U << STEPPER_CH_M1),
    (uint8_t)(1U << STEPPER_CH_M2)
};

void Stepper_Init(void);

stepper_status_t Stepper_SetFrequency(uint32_t freqHz);
uint32_t Stepper_GetFrequency(void);


/* chanfreq：0=按设置的固定频率输出；1=输出过程中频率按脉冲数先升后降 */
stepper_status_t Stepper_Start(stepper_motor_t motorins, uint32_t pulses, uint8_t chanfreq);
stepper_status_t Stepper_RunContinuous(stepper_motor_t motorins);
stepper_status_t Stepper_Stop(stepper_motor_t motorins);


#ifdef __cplusplus
}
#endif

#endif /* __STEPPER_H__ */
