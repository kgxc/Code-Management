/* USER CODE BEGIN Header */
/* you can remove the copyright */
/*
 * Copyright 2020-2026 Yuntu Microelectronics Co., Ltd.
 * All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 * 
 * @file main.c
 * @brief 
 * 
 */

/* USER CODE END Header */
#include "sdk_project_config.h"
/* Includes ------------------------------------------------------------------*/
/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "Key.h"
#include "Uart.h"
#include "Delay.h"
#include "Moto_action.h"
#include "ADC.h"
#include "Stepper.h"
#include "Timer.h"
#include "DRV8434.h"
#include "MotoSys.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */
/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
adc_sample_t adcMV = {0};
/* USER CODE END PV */

/* Private function declare --------------------------------------------------*/
/* USER CODE BEGIN PFDC */
void System_Init(void);
/* USER CODE END PFDC */
static void Board_Init(void);

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
void task_10ms(void)
{
    uint8_t ret = 0;
    ret  = ADC_ReadM1StlVoltage();
    ret |= ADC_ReadM2StlVoltage();
//	  if(pMotoSys->motorRunning)
//		{
//		    UART_Printf("ret = %d, m1_Vol = %d, m2_Vol = %d\r\n", ret, padcMV->m1_stl_mv, padcMV->m2_stl_mv);
//		}
    
}


void task_20ms(void)
{
    uint8_t ret = ADC_ReadBatteryVoltage();
//    UART_Printf("ret = %d, vbat = %d\r\n", ret, padcMV->bat_mv);
	  
	  
}


void task_100ms(void)
{
    
}


void task_1000ms(void)
{
//	  UART_Printf("TEST git \r\n");
// hello word！
}
/* USER CODE END 0 */


/**
 * @brief  The application entry point.
 * @retval int
 */
int main(void)
{
    /* USER CODE BEGIN 1 */
    /* USER CODE END 1 */ 
    Board_Init();
    UART_Printf("Board_Init OK!\r\n");
    /* USER CODE BEGIN 2 */
    System_Init();
    UART_Printf("System_Init OK!\r\n");
    
    
    /* USER CODE END 2 */

    /* Infinite loop */
    /* USER CODE BEGIN WHILE */
    while(1)
    {
        /* USER CODE END WHILE */
        /* USER CODE BEGIN 3 */
			   
        TIMER_TaskProcess();

//        Motor_ActionTest();
			
        if(padcMV->bat_mv >= 9000U && padcMV->bat_mv <= 16000U)
        {
            Moto_ActionHandler();
        }
    }
    /* USER CODE END 3 */
}



/* USER CODE BEGIN 4 */
static void Board_Init(void)
{
	  /* Clock: FIRC system clock, FXOSC 40MHz, gate peripheral clocks for UART1/ADC0/eTMR0/eTMR1 */
    CLOCK_SYS_Init(g_clockManConfigsArr, CLOCK_MANAGER_CONFIG_CNT, g_clockManCallbacksArr, CLOCK_MANAGER_CALLBACK_CNT);
    if(STATUS_SUCCESS != CLOCK_SYS_UpdateConfiguration(CLOCK_MANAGER_ACTIVE_INDEX,CLOCK_MANAGER_POLICY_AGREEMENT))
    {
        /* USER CODE BEGIN ERROR_HANDLER 1 */
        SystemSoftwareReset();
        /* USER CODE END ERROR_HANDLER 1 */
    }
    /* Interrupts: global enable */
    INT_SYS_ConfigInit();

    /* Pins: SWD debug port (PTA4/PTC4/PTA5), UART1 (PTC6/PTC7), ADC0_AN3 (PTA7), eTMR PWM (PTD16=eTMR0_CH1, PTC15=eTMR1_CH3), buttons (PTD5/PTD6/PTD7 with internal pull-up) */
    PINS_DRV_Init(NUM_OF_CONFIGURED_PINS0, g_pin_mux_InitConfigArr0);

    /* UART1 = instance 1, 115200 8N1, interrupt-driven */
    UART_DRV_Init(1U, &uart_config0_State, &uart_config0);

    /* eTMR0 = instance 0, PWM: CH1->PTB13(M1_STEP), CH0->PTD15(M2_STEP) */
    eTMR_DRV_Init(0U, &ETMR_CM_Config0, &ETMR_CM_Config0_State);
    eTMR_DRV_InitPwm(0U, &ETMR_PWM_Config0);
    
    /* GPIO pin interrupt: PTE0 / PTE2 riseing-edge */
//    INT_SYS_SetPriority(GPIOE_IRQn, 3U);
//    INT_SYS_ClearPending(GPIOE_IRQn);
//    INT_SYS_EnableIRQ(GPIOE_IRQn);
}

void System_Init(void)
{
    /* 系统时基：时钟与全局中断初始化完成后立即启动，保证上电即开始计时 */
    TIMER_Init();
	
    /* 步进电机 STEP 脉冲驱动：频率可设、脉冲数精确（eTMR0 溢出中断计数） */
    Stepper_Init();
	
    /* ADC0: PTA7=BAT_AD(12V分压), PTC0=M1_STL, PTC1=M2_STL (DRV8434 TRQ_CNT) */
    ADC_Init();
	  
    Key_Init();
    DRV8434_Init();

}


/* USER CODE END 4 */
