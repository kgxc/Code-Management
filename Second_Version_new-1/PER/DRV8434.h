#ifndef __DRV8434_H__
#define __DRV8434_H__

#include <stdint.h>
#include "pins_driver.h"


/* 共用引脚 */
#define DRV8434_ENABLE_GPIO     (GPIOD)
#define DRV8434_ENABLE_PIN      (1U)
#define DRV8434_ENABLE_PORT     (PCTRLD)
#define DRV8434_VREF_GPIO       (GPIOC)
#define DRV8434_VREF_PIN        (9U)
#define DRV8434_NSLEEP_GPIO     (GPIOA)
#define DRV8434_NSLEEP_PIN      (1U)

/* M1 驱动细分模式选择引脚 */
#define DRV8434_M1_M0_GPIO      (GPIOE)
#define DRV8434_M1_M0_PIN       (6U)
#define DRV8434_M1_M0_PORT      (PCTRLA)
#define DRV8434_M1_M1_GPIO      (GPIOA)
#define DRV8434_M1_M1_PORT      (PCTRLA)
#define DRV8434_M1_M1_PIN       (12U)
#define DRV8434_M1_REP_GPIO      (GPIOE)
#define DRV8434_M1_REP_PIN       (2U)
#define DRV8434_M1_DIR_GPIO      (GPIOE)
#define DRV8434_M1_DIR_PIN       (1U)

/* M2 驱动细分模式选择引脚 */
#define DRV8434_M2_M0_GPIO      (GPIOA)
#define DRV8434_M2_M0_PIN       (11U)
#define DRV8434_M2_M0_PORT      (PCTRLA)
#define DRV8434_M2_M1_GPIO      (GPIOE)
#define DRV8434_M2_M1_PIN       (10U)
#define DRV8434_M2_M1_PORT      (PCTRLE)
#define DRV8434_M2_REP_GPIO      (GPIOE)
#define DRV8434_M2_REP_PIN       (0U)
#define DRV8434_M2_DIR_GPIO      (GPIOE)
#define DRV8434_M2_DIR_PIN       (11U)


/* m1_stl_mv */
#define    M1_STL_MIN     (200U)  //最小电压
#define    M1_STL_MAX     (2300U)  //空载最大电压
#define    M1_STL_STALL   (1500U)  //堵转电压

/* m2_stl_mv */
#define    M2_STL_MIN     (200U)  //最小电压
#define    M2_STL_MAX     (2300U)  //空载最大电压
#define    M2_STL_STALL   (1500U)  //堵转电压



#ifdef __cplusplus
extern "C" {
#endif


#define   DRV8434_VREF_ON(x)     PINS_DRV_WritePin(DRV8434_VREF_GPIO, DRV8434_VREF_PIN, x)       //1:使能, 0:禁用
#define   DRV8434_NSLEEP(x)   PINS_DRV_WritePin(DRV8434_NSLEEP_GPIO, DRV8434_NSLEEP_PIN, x)   //1:使能, 0:禁用
#define   DRV8434_ENABLE(x)   PINS_DRV_WritePin(DRV8434_ENABLE_GPIO, DRV8434_ENABLE_PIN, x)   //1:使能, 0:禁用

/* m1 */
#define    DRV8434M1_M0(x)    PINS_DRV_WritePin(DRV8434_M1_M0_GPIO, DRV8434_M1_M0_PIN, x)
#define    DRV8434M1_M1(x)    PINS_DRV_WritePin(DRV8434_M1_M1_GPIO, DRV8434_M1_M1_PIN, x)
#define    DRV8434M1_REP(x)    PINS_DRV_WritePin(DRV8434_M1_REP_GPIO, DRV8434_M1_REP_PIN, x)  //禁用失速报告


/* m2 */
#define    DRV8434M2_M0(x)    PINS_DRV_WritePin(DRV8434_M2_M0_GPIO, DRV8434_M2_M0_PIN, x)
#define    DRV8434M2_M1(x)    PINS_DRV_WritePin(DRV8434_M2_M1_GPIO, DRV8434_M2_M1_PIN, x)
#define    DRV8434M2_REP(x)    PINS_DRV_WritePin(DRV8434_M2_REP_GPIO, DRV8434_M2_REP_PIN, x)  //禁用失速报告


void DRV8434_Init(void);

/* ENABLE引脚的高阻态控制 */
void DRV8434_ENABLE_HiZ(void);

/* M1 细分模式选择引脚(M1)的高阻态控制 */
void DRV8434M1_M1_HiZ(void);
void DRV8434M1_M1_Output(uint8_t level);
void DRV8434M1_M0_HiZ(void);

/* M2 细分模式选择引脚(M0/M1)的高阻态控制 */
void DRV8434M2_M0_HiZ(void);
void DRV8434M2_M1_HiZ(void);



#ifdef __cplusplus
}
#endif

#endif
