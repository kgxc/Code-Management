#include "Moto_action.h"
#include "Stepper.h"
#include "DRV8434.h"
#include "ADC.h"
#include "MotoSys.h"
#include "TIMER.h"
#include "Uart.h"
#include "Delay.h"

#define    USE_LOW_RPM_MODE

#define    M1_MID                 340
#define    M1_TOP                 528
#define    M1_MID_DIFF_TOP        (M1_TOP - M1_MID)
#define    M2_MOVE_NUM            200

#define    M1_MID1                 100
#define    M1_TOP1                 200
#define    M1_MID_DIFF_TOP1        (M1_TOP1 - M1_MID1)
#define    M2_MOVE_NUM1            205

#define    MOTOR_STALL_THRESHOLD  2100       //堵转阈值电压
#define    CBTIME_600HZ(x)              (((uint32_t)(x)*1000)/(600))  
#define    CBTIME_500HZ(x)              (((uint32_t)(x)*1000)/(500))  
#define    CBTIME_400HZ(x)              (((uint32_t)(x)*1000)/(400)) 


void MotorStep1_CallBack(void);
void MotorStep2_CallBack(void);
void MotorSingleStep_CallBack(void);
void MotorMicroStep2_CallBack(void);
void MotorMicroStep3_CallBack(void);

void MotorMicroStep2_CallBack1(void);
void MotorMicroStep3_CallBack1(void);


void callback(void);
void callback1(void);

/*** 测试函数 ***/
void callback(void)
{
    Stepper_Stop(STEPPER_M1);
    DRV8434_ENABLE(0);
    Kill_Timer(callback);
}
void callback1(void)
{
    DRV8434_ENABLE(0);
    Kill_Timer(callback1);
	  pMotoSys->motorRunning = 0U;
}
void callback2(void)
{
    DRV8434_ENABLE(0);
    PINS_DRV_WritePin(GPIOB, 13, 0);
    Kill_Timer(callback2);  
}

void Motor_TestFull(void)  
{
//    DRV8434_ENABLE(1);
//    PINS_DRV_WritePin(GPIOB, 13, 1);
//    Set_Timer(callback2, 1000);
//	  DRV8434_ENABLE(1);
//	  Stepper_SetFrequency(600);
//	  Stepper_M1_Dir(FORWARD);      //REVERSE(下移), FORWARD(上移)
//    Stepper_Start(STEPPER_M1, 70, 0);	
//	  Set_Timer(callback1, 500);
	  Stepper_Stop(STEPPER_M1);
    DRV8434_ENABLE(0);
	  pMotoSys->motorRunning = 0U;
	
	  
}
void Motor_TestPWM(void)
{
	  
    DRV8434_ENABLE(1);
	  Stepper_SetFrequency(2000);
//	  Stepper_M1_Dir(FORWARD);      //REVERSE(下移), FORWARD(上移)
//    Stepper_Start(STEPPER_M1, 70, 0); 
	  Stepper_M1_Dir(REVERSE);        //REVERSE(左移), FORWARD(右移)
//    Stepper_Start(STEPPER_M2, 205, 0);  
	  Stepper_RunContinuous(STEPPER_M1); 
//    Set_Timer(callback1, 500);
}
void Motor_Test(void)
{
//    DRV8434_ENABLE(1);
//    Stepper_M1_Dir(FORWARD);
//    Stepper_SetFrequency(200);
//    Stepper_RunContinuous(STEPPER_M1);   //连续输出2sPWM
//    Set_Timer(callback, 4000);  
    DRV8434_ENABLE(1);
	  Stepper_SetFrequency(600);
	  Stepper_M2_Dir(FORWARD);      //REVERSE(下移), FORWARD(上移)
    Stepper_Start(STEPPER_M2, 205, 0);	
	  Set_Timer(callback1, 1000);
}


/********* 功能函数 *********/
#ifdef USE_LOW_RPM_MODE

void MotorM1_Defaultcb(void)
{
    Stepper_Stop(STEPPER_M1);
    DRV8434_ENABLE(0);
    Kill_Timer(MotorM1_Defaultcb);
    pMotoSys->step = STEP2;
}
void MotorM2_Defaultcb(void)
{
    Stepper_Stop(STEPPER_M2);
    DRV8434_ENABLE(0);
    Kill_Timer(MotorM2_Defaultcb);
    pMotoSys->step = STEP3;
}
void MotorM1_LastDefaultcb(void)
{
    DRV8434_ENABLE(0);
    pMotoSys->currPos = DEFAULT;
	  pMotoSys->motorRunning = 0U;
    Kill_Timer(MotorM1_LastDefaultcb);
    pMotoSys->initDone = 1;
    pMotoSys->step = STEP1;
}

void SYS_Start_Default(void)
{
//    ADC_ReadBatteryVoltage();
    switch(pMotoSys->step)
    {
        case STEP1:
            /* 1.驱动电机 M1 堵停 */
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(REVERSE);
            Stepper_SetFrequency(600);
            Stepper_RunContinuous(STEPPER_M1);
            Set_Timer(MotorM1_Defaultcb, 500); //M1执行1.5s,堵停的时长根据实际定
            pMotoSys->step = STEP_NONE;
            break;

        case STEP2:
            /* 2.驱动电机 M2 堵停 */
            DRV8434_ENABLE(1);
            Stepper_M2_Dir(REVERSE);
            Stepper_SetFrequency(600);
            Stepper_RunContinuous(STEPPER_M2);
            Set_Timer(MotorM2_Defaultcb, 420); //M2执行1.5s,堵停的时长根据实际定
            pMotoSys->step = STEP_NONE;
            break;

        case STEP3:
            /* 3.驱动电机 M1 使模块1运动到一半 */
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(FORWARD);
            Stepper_SetFrequency(600);
            Stepper_Start(STEPPER_M1, 110, 0);
            Set_Timer(MotorM1_LastDefaultcb, CBTIME_600HZ(600));
            pMotoSys->step = STEP_NONE;
            break;

        case STEP_NONE:
            break;

        default:
            break;
    }
 
}

void  Default_to_Pos1(void)
{
    switch(pMotoSys->step)
    {
        case STEP1:
            /* 1.驱动电机 M1 堵停  */
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(REVERSE);
            Stepper_SetFrequency(600);
            Stepper_Start(STEPPER_M1, 110, 0);
            Set_Timer(MotorStep1_CallBack, CBTIME_600HZ(110));
            pMotoSys->step = STEP_NONE;
            break;

        case STEP2:
            /* 2.驱动电机 M2 堵停 */
            DRV8434_ENABLE(1);
            Stepper_M2_Dir(FORWARD);
            Stepper_SetFrequency(600);
            Stepper_Start(STEPPER_M2, 205, 0);
            Set_Timer(MotorStep2_CallBack, CBTIME_600HZ(205));
            pMotoSys->step = STEP_NONE;
            break;

        case STEP_NONE:
            break;

        default:
            break;
    }
    
}

void Pos1_to_Default(void)
{
    switch(pMotoSys->step)
    {
        case STEP1:
            /* 1.驱动电机 M2 堵停 */
            DRV8434_ENABLE(1);
            Stepper_M2_Dir(REVERSE);
            Stepper_SetFrequency(600);
            Stepper_Start(STEPPER_M2, 205, 0);
            Set_Timer(MotorStep1_CallBack, CBTIME_600HZ(205));
            pMotoSys->step = STEP_NONE;
            break;

        case STEP2:
            /* 2.驱动电机 M1  */
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(FORWARD);
            Stepper_SetFrequency(600);
            Stepper_Start(STEPPER_M1, 110, 0);
            Set_Timer(MotorStep2_CallBack, CBTIME_600HZ(110));
            pMotoSys->step = STEP_NONE;
            break;

        case STEP_NONE:
            break;

        default:
            break;
    }

}

void Pos1_to_Pos2(void)
{
    switch(pMotoSys->step)
    {
        case STEP1:
            /* 1.驱动电机 M2 堵停*/
            DRV8434_ENABLE(1);
            Stepper_M2_Dir(REVERSE);
            Stepper_SetFrequency(600);
            Stepper_Start(STEPPER_M2, 205, 0);
            Set_Timer(MotorStep1_CallBack, CBTIME_600HZ(205));
            pMotoSys->step = STEP_NONE;
            break;

        case STEP2:
            /* 2.驱动电机 M1 堵停 */
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(FORWARD);
            Stepper_SetFrequency(600);
            Stepper_Start(STEPPER_M1, 110, 0);
            Set_Timer(MotorMicroStep2_CallBack, CBTIME_600HZ(110));
            pMotoSys->step = STEP_NONE;
            break;
				
				case STEP3:
					  /* 2.驱动电机 M1 堵停 */
				    DELAY_Ms(20);
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(FORWARD);
            Stepper_SetFrequency(500);
            Stepper_Start(STEPPER_M1, 1140, 0);
            Set_Timer(MotorMicroStep3_CallBack, 2300);
            pMotoSys->step = STEP_NONE;
				    break;

        case STEP_NONE:
            break;

        default:
            break;
    }

}

void Default_to_Pos2(void)
{
    switch(pMotoSys->step)
    {
        case STEP1:
            /* 驱动电机 M1 堵停*/
				    DRV8434M1_M0_HiZ();    // 1/16微步模式
//				    DRV8434M1_M0(0);
				    DRV8434M1_M1(1);
//				    DRV8434M1_M1_HiZ();
				
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(FORWARD);
            Stepper_SetFrequency(500);
            Stepper_Start(STEPPER_M1, 1140, 0);
            Set_Timer(MotorSingleStep_CallBack, 2300);
            pMotoSys->step = STEP_NONE;
            break;

        case STEP_NONE:
            break;

        default:
            break;
    }

}

void Pos2_to_Default(void)
{
    switch(pMotoSys->step)
    {
        case STEP1:
            /* 驱动电机 M1  */
				    DRV8434M1_M0_HiZ();    // 1/16微步模式
//				    DRV8434M1_M0(0);
				    DRV8434M1_M1(1);
//				    DRV8434M1_M1_HiZ();
				    
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(REVERSE);
            Stepper_SetFrequency(500);
            Stepper_Start(STEPPER_M1, 1140, 0);
            Set_Timer(MotorSingleStep_CallBack, 2300);
            pMotoSys->step = STEP_NONE;
            break;

        case STEP_NONE:
            break;

        default:
            break;
    }

}

void Pos2_to_Pos1(void)
{
    switch(pMotoSys->step)
    {
        case STEP1:
            /* 1.驱动电机 M1 堵停*/
				    DRV8434M1_M0_HiZ();
				    DRV8434M1_M1(1);
				    DELAY_Ms(20);
				
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(REVERSE);
            Stepper_SetFrequency(600);
            Stepper_Start(STEPPER_M1, 1140, 0);
            Set_Timer(MotorStep1_CallBack, 1900);
            pMotoSys->step = STEP_NONE;
            break;

        case STEP2:
					  /* 1.驱动电机 M1 堵停*/
				    PINS_DRV_SetPinDirection(DRV8434_M1_M0_GPIO, DRV8434_M1_M0_PIN, GPIO_OUTPUT_DIRECTION);
	          PINS_DRV_SetPullSel(DRV8434_M1_M0_PORT, DRV8434_M1_M0_PIN, PCTRL_INTERNAL_PULL_DOWN_ENABLED);
				    DRV8434M1_M0(0);
            DRV8434M1_M1(0);
				    DELAY_Ms(20);
				
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(REVERSE);
            Stepper_SetFrequency(600);
            Stepper_Start(STEPPER_M1, 110, 0);
            Set_Timer(MotorMicroStep2_CallBack1, CBTIME_600HZ(110));
            pMotoSys->step = STEP_NONE;
            break;
				
				case STEP3:
					  /* 2.驱动电机 M2 堵停*/
            DRV8434_ENABLE(1);
            Stepper_M2_Dir(FORWARD);
            Stepper_SetFrequency(600);
            Stepper_Start(STEPPER_M2, 205, 0);
            Set_Timer(MotorMicroStep3_CallBack1, CBTIME_600HZ(205));
            pMotoSys->step = STEP_NONE;
					  break;

        case STEP_NONE:
            break;

        default:
            break;
    }

}

// 多步回调函数
void MotorStep1_CallBack(void)
{
    DRV8434_ENABLE(0);
    Kill_Timer(MotorStep1_CallBack);
    pMotoSys->step = STEP2;
}
void MotorStep2_CallBack(void)
{
    DRV8434_ENABLE(0);
    
    if(pMotoSys->keyNum == KEY_1){
        pMotoSys->currPos = POS1;
    }
    else if(pMotoSys->keyNum == KEY_2){
        pMotoSys->currPos = POS2;
    }
    else if(pMotoSys->keyNum == KEY_3){
        pMotoSys->currPos = DEFAULT;
    }
    pMotoSys->motorRunning = 0U;
    Kill_Timer(MotorStep2_CallBack);
    pMotoSys->step = STEP1;
}
void MotorMicroStep2_CallBack(void)
{
    DRV8434_ENABLE(0);
	  DRV8434M1_M0_HiZ();    // 1/16微步模式
//	  DRV8434M1_M0(0);       // 1/4微步模式
    DRV8434M1_M1(1);
//	  DRV8434M1_M1_HiZ();
    Kill_Timer(MotorMicroStep2_CallBack);
    pMotoSys->step = STEP3;
}
void MotorMicroStep3_CallBack(void)
{
    DRV8434_ENABLE(0);
	  PINS_DRV_SetPinDirection(DRV8434_M1_M0_GPIO, DRV8434_M1_M0_PIN, GPIO_OUTPUT_DIRECTION);
	  PINS_DRV_SetPullSel(DRV8434_M1_M0_PORT, DRV8434_M1_M0_PIN, PCTRL_INTERNAL_PULL_DOWN_ENABLED);
//	  PINS_DRV_SetPinDirection(DRV8434_M1_M1_GPIO, DRV8434_M1_M1_PIN, GPIO_OUTPUT_DIRECTION);
//    PINS_DRV_SetPullSel(DRV8434_M1_M1_PORT, DRV8434_M1_M1_PIN, PCTRL_INTERNAL_PULL_DOWN_ENABLED);
    DRV8434M1_M0(0);
    DRV8434M1_M1(0);
    if(pMotoSys->keyNum == KEY_1){
        pMotoSys->currPos = POS1;
    }
    else if(pMotoSys->keyNum == KEY_2){
        pMotoSys->currPos = POS2;
    }
    else if(pMotoSys->keyNum == KEY_3){
        pMotoSys->currPos = DEFAULT;
    }
    pMotoSys->motorRunning = 0U;
    Kill_Timer(MotorMicroStep3_CallBack);
    pMotoSys->step = STEP1;
}

void MotorMicroStep2_CallBack1(void)
{
    DRV8434_ENABLE(0);
    Kill_Timer(MotorMicroStep2_CallBack1);
    pMotoSys->step = STEP3;
}
void MotorMicroStep3_CallBack1(void)
{
    DRV8434_ENABLE(0);

    if(pMotoSys->keyNum == KEY_1){
        pMotoSys->currPos = POS1;
    }
    else if(pMotoSys->keyNum == KEY_2){
        pMotoSys->currPos = POS2;
    }
    else if(pMotoSys->keyNum == KEY_3){
        pMotoSys->currPos = DEFAULT;
    }
    pMotoSys->motorRunning = 0U;
    Kill_Timer(MotorMicroStep3_CallBack1);
    pMotoSys->step = STEP1;
}



//单步回调函数
void MotorSingleStep_CallBack(void)
{
    DRV8434_ENABLE(0);	  
	  PINS_DRV_SetPinDirection(DRV8434_M1_M0_GPIO, DRV8434_M1_M0_PIN, GPIO_OUTPUT_DIRECTION);
	  PINS_DRV_SetPullSel(DRV8434_M1_M0_PORT, DRV8434_M1_M0_PIN, PCTRL_INTERNAL_PULL_DOWN_ENABLED);
//	  PINS_DRV_SetPinDirection(DRV8434_M1_M1_GPIO, DRV8434_M1_M1_PIN, GPIO_OUTPUT_DIRECTION);
//    PINS_DRV_SetPullSel(DRV8434_M1_M1_PORT, DRV8434_M1_M1_PIN, PCTRL_INTERNAL_PULL_DOWN_ENABLED);
    DRV8434M1_M0(0);
    DRV8434M1_M1(0);
    if(pMotoSys->keyNum == KEY_1){
        pMotoSys->currPos = POS1;
    }
    else if(pMotoSys->keyNum == KEY_2){
        pMotoSys->currPos = POS2;
    }
    else if(pMotoSys->keyNum == KEY_3){
        pMotoSys->currPos = DEFAULT;
    }
    pMotoSys->motorRunning = 0U;
		
    Kill_Timer(MotorSingleStep_CallBack);
    pMotoSys->step = STEP1;
}


#else

void MotorM1_LastDefaultcb(void)
{
    DRV8434_ENABLE(0);
    pMotoSys->currPos = DEFAULT;
    pMotoSys->motorRunning = 0U;
    Kill_Timer(MotorM1_LastDefaultcb);
    pMotoSys->initDone = 1;
    pMotoSys->step = STEP1;
}

void SYS_Start_Default(void)
{
    ADC_ReadBatteryVoltage();
    switch(pMotoSys->step)
    {
        case STEP1:
            /* 1.驱动电机 M1 堵停 */
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(REVERSE);
            Stepper_SetFrequency(800);
            Stepper_RunContinuous(STEPPER_M1);
            pMotoSys->step = STEP_NONE;
            break;

        case STEP2:
            /* 2.驱动电机 M2 堵停 */
            DRV8434_ENABLE(1);
            Stepper_M2_Dir(REVERSE);
            Stepper_SetFrequency(800);
            Stepper_RunContinuous(STEPPER_M2);
            pMotoSys->step = STEP_NONE;
            break;

        case STEP3:
            /* 3.驱动电机 M1 使模块1运动到一半 */
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(FORWARD);
            Stepper_SetFrequency(800);
            Stepper_Start(STEPPER_M1, M1_MID, 0);
            Set_Timer(MotorM1_LastDefaultcb, CBTIME(M1_MID));
            pMotoSys->step = STEP_NONE;
            break;

        case STEP_NONE:
            if(padcMV->m1_stl_mv <= MOTOR_STALL_THRESHOLD )
            {
                Stepper_Stop(STEPPER_M1);
                DRV8434_ENABLE(0);
                pMotoSys->step = STEP2;
            }
            if(padcMV->m2_stl_mv <= MOTOR_STALL_THRESHOLD )
            {
                Stepper_Stop(STEPPER_M2);
                DRV8434_ENABLE(0);
                pMotoSys->step = STEP3;
            }
            break;

        default:
            break;
    }
 
}



void  Default_to_Pos1(void)
{
    switch(pMotoSys->step)
    {
        case STEP1:
            /* 1.驱动电机 M1 堵停  */
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(REVERSE);
            Stepper_SetFrequency(800);
            Stepper_RunContinuous(STEPPER_M1);
            pMotoSys->step = STEP_NONE;
            break;

        case STEP2:
            /* 2.驱动电机 M2 堵停 */
            DRV8434_ENABLE(1);
            Stepper_M2_Dir(FORWARD);
            Stepper_SetFrequency(800);
            Stepper_RunContinuous(STEPPER_M2);
            pMotoSys->step = STEP_NONE;
            break;

        case STEP_NONE:
            if(padcMV->m1_stl_mv <= MOTOR_STALL_THRESHOLD )
            {
                Stepper_Stop(STEPPER_M1);
                DRV8434_ENABLE(0);
                pMotoSys->step = STEP2;
            }
            if(padcMV->m2_stl_mv <= MOTOR_STALL_THRESHOLD )
            {
                Stepper_Stop(STEPPER_M2);
                DRV8434_ENABLE(0);
                if(pMotoSys->keyNum == KEY_1){
                    pMotoSys->currPos = POS1;
                }
                else if(pMotoSys->keyNum == KEY_2){
                    pMotoSys->currPos = POS2;
                }
                else if(pMotoSys->keyNum == KEY_3){
                    pMotoSys->currPos = DEFAULT;
                }
                pMotoSys->motorRunning = 0U;
                pMotoSys->step = STEP1;
            }
            break;

        default:
            break;
    }
    
}

void Pos1_to_Default(void)
{
    switch(pMotoSys->step)
    {
        case STEP1:
            /* 1.驱动电机 M2  */
            DRV8434_ENABLE(1);
            Stepper_M2_Dir(REVERSE);
            Stepper_SetFrequency(800);
            Stepper_RunContinuous(STEPPER_M2);
            pMotoSys->step = STEP_NONE;
            break;

        case STEP2:
            /* 2.驱动电机 M1  */
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(FORWARD);
            Stepper_SetFrequency(800);
            Stepper_Start(STEPPER_M1, M1_MID, 0);
            Set_Timer(MotorStep2_CallBack, CBTIME(M1_MID));
            pMotoSys->step = STEP_NONE;
            break;

        case STEP_NONE:
            if(padcMV->m2_stl_mv <= MOTOR_STALL_THRESHOLD)
            {
                Stepper_Stop(STEPPER_M2);
                DRV8434_ENABLE(0);
                pMotoSys->step = STEP2;
            }
            break;

        default:
            break;
    }

}

void Pos1_to_Pos2(void)
{
    switch(pMotoSys->step)
    {
        case STEP1:
            /* 1.驱动电机 M2  */
            DRV8434_ENABLE(1);
            Stepper_M2_Dir(REVERSE);
            Stepper_SetFrequency(800);
            Stepper_RunContinuous(STEPPER_M2);
            pMotoSys->step = STEP_NONE;
            break;

        case STEP2:
            /* 2.驱动电机 M1  */
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(FORWARD);
            Stepper_SetFrequency(800);
            Stepper_RunContinuous(STEPPER_M1);
            pMotoSys->step = STEP_NONE;
            break;

        case STEP_NONE:
            if( padcMV->m2_stl_mv <= MOTOR_STALL_THRESHOLD )
            {
                Stepper_Stop(STEPPER_M2);
                DRV8434_ENABLE(0);
                pMotoSys->step = STEP2;
            }
            if( padcMV->m1_stl_mv <= MOTOR_STALL_THRESHOLD )
            {
                Stepper_Stop(STEPPER_M1);
                DRV8434_ENABLE(0);
                if(pMotoSys->keyNum == KEY_1){
                    pMotoSys->currPos = POS1;
                }
                else if(pMotoSys->keyNum == KEY_2){
                    pMotoSys->currPos = POS2;
                }
                else if(pMotoSys->keyNum == KEY_3){
                    pMotoSys->currPos = DEFAULT;
                }
                pMotoSys->motorRunning = 0U;
                pMotoSys->step = STEP1;
            }
            break;

        default:
            break;
    }

}

void Default_to_Pos2(void)
{
    switch(pMotoSys->step)
    {
        case STEP1:
            /* 驱动电机 M1  */
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(FORWARD);
            Stepper_SetFrequency(800);
            Stepper_RunContinuous(STEPPER_M1);
            pMotoSys->step = STEP_NONE;
            break;

        case STEP_NONE:
            if( padcMV->m1_stl_mv <= MOTOR_STALL_THRESHOLD )
            {
                Stepper_Stop(STEPPER_M1);
                DRV8434_ENABLE(0);
                if(pMotoSys->keyNum == KEY_1){
                    pMotoSys->currPos = POS1;
                }
                else if(pMotoSys->keyNum == KEY_2){
                    pMotoSys->currPos = POS2;
                }
                else if(pMotoSys->keyNum == KEY_3){
                    pMotoSys->currPos = DEFAULT;
                }
                pMotoSys->motorRunning = 0U;
                pMotoSys->step = STEP1;
            }
            break;

        default:
            break;
    }

}

void Pos2_to_Default(void)
{
    switch(pMotoSys->step)
    {
        case STEP1:
            /* 驱动电机 M1  */
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(REVERSE);
            Stepper_SetFrequency(800);
            Stepper_Start(STEPPER_M1, M1_MID_DIFF_TOP, 0);
            Set_Timer(MotorSingleStep_CallBack, CBTIME(M1_MID_DIFF_TOP));
            pMotoSys->step = STEP_NONE;
            break;

        case STEP_NONE:
            break;

        default:
            break;
    }

}

void Pos2_to_Pos1(void)
{
    switch(pMotoSys->step)
    {
        case STEP1:
            /* 1.驱动电机 M1  */
            DRV8434_ENABLE(1);
            Stepper_M1_Dir(REVERSE);
            Stepper_SetFrequency(800);
            Stepper_RunContinuous(STEPPER_M1);
            pMotoSys->step = STEP_NONE;
            break;

        case STEP2:
            /* 2.驱动电机 M2  */
            DRV8434_ENABLE(1);
            Stepper_M2_Dir(FORWARD);
            Stepper_SetFrequency(800);
            Stepper_RunContinuous(STEPPER_M2);
            pMotoSys->step = STEP_NONE;
            break;

        case STEP_NONE:
            if( padcMV->m1_stl_mv <= MOTOR_STALL_THRESHOLD )
            {
                Stepper_Stop(STEPPER_M1);
                DRV8434_ENABLE(0);
                pMotoSys->step = STEP2;
            }
            if( padcMV->m2_stl_mv <= MOTOR_STALL_THRESHOLD )
            {
                Stepper_Stop(STEPPER_M2);
                DRV8434_ENABLE(0);
                if(pMotoSys->keyNum == KEY_1){
                    pMotoSys->currPos = POS1;
                }
                else if(pMotoSys->keyNum == KEY_2){
                    pMotoSys->currPos = POS2;
                }
                else if(pMotoSys->keyNum == KEY_3){
                    pMotoSys->currPos = DEFAULT;
                }
                pMotoSys->motorRunning = 0U;
                pMotoSys->step = STEP1;
            }
            break;

        default:
            break;
    }

}

// 多步回调函数
void MotorStep1_CallBack(void)
{
    DRV8434_ENABLE(0);
    Kill_Timer(MotorStep1_CallBack);
    pMotoSys->step = STEP2;
}
void MotorStep2_CallBack(void)
{
    DRV8434_ENABLE(0);
    
    if(pMotoSys->keyNum == KEY_1){
        pMotoSys->currPos = POS1;
    }
    else if(pMotoSys->keyNum == KEY_2){
        pMotoSys->currPos = POS2;
    }
    else if(pMotoSys->keyNum == KEY_3){
        pMotoSys->currPos = DEFAULT;
    }
    pMotoSys->motorRunning = 0U;
    Kill_Timer(MotorStep2_CallBack);
    pMotoSys->step = STEP1;
}

//单步回调函数
void MotorSingleStep_CallBack(void)
{
    DRV8434_ENABLE(0);
    
    if(pMotoSys->keyNum == KEY_1){
        pMotoSys->currPos = POS1;
    }
    else if(pMotoSys->keyNum == KEY_2){
        pMotoSys->currPos = POS2;
    }
    else if(pMotoSys->keyNum == KEY_3){
        pMotoSys->currPos = DEFAULT;
    }
    pMotoSys->motorRunning = 0U;
    Kill_Timer(MotorSingleStep_CallBack);
    pMotoSys->step = STEP1;
}

#endif


