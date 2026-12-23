#ifndef _KEY_H_
#define _KEY_H_

#include <stdint.h>
#include "pins_driver.h"

/* 按键值 */
typedef enum
{
    KEY_NONE = 0U,  /* 无按键 */
    KEY_1    = 1U,  /* PTD7  位置1 */
    KEY_2    = 2U,  /* PTD6  位置2 */
    KEY_3    = 3U   /* PTD5  默认位置 */
} key_value_t;

/* 按键数量 */
#define KEY_COUNT          (3U)

/* 连续多少次扫描确认一次有效电平变化，用于消抖 */
#define KEY_DEBOUNCE_TICKS (4U)

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 初始化按键状态机，需在 PINS_DRV_Init() 之后调用
 */
void Key_Init(void);

/*
 * 周期扫描（建议每5ms调用一次）
 * 返回：按下边沿确认后返回对应键值1/2/3，否则返回 KEY_NONE
 */
uint8_t Key_Scan(void);

/*
 * 读取并清除锁存的按键值
 * 返回：最近一次按下的键值1/2/3，无则为 KEY_NONE
 */
uint8_t Key_GetValue(void);

#ifdef __cplusplus
}
#endif

#endif /* _KEY_H_ */
