#include "MotoSys.h"
#include "Moto_action.h"
#include "Key.h"
#include "Uart.h"


MotoSys_t MotoSys = {0};

void Moto_ActionHandler(void)     //放main的while(1)中
{
    if (pMotoSys->initDone == 0)  //上电后首先运动到默认位置
    {
        SYS_Start_Default();
    }
    else
    {
        Key_Scan();
			
        switch (pMotoSys->currPos)
        {
            //当前处于默认位置
            case DEFAULT:  
                
                if(pMotoSys->keyNum == KEY_1 && pMotoSys->motorRunning )          //按下位置1按键
                {
									  
                    Default_to_Pos1();
                }
                else if(pMotoSys->keyNum == KEY_2 && pMotoSys->motorRunning )     //按下位置2按键
                {
									  
                    Default_to_Pos2();
                }
                
                break;

            //当前处于位置1
            case POS1:  
                
                if(pMotoSys->keyNum == KEY_3 && pMotoSys->motorRunning )          //按下默认位置按键
                {
									  
                    Pos1_to_Default();
                }
                else if(pMotoSys->keyNum == KEY_2 && pMotoSys->motorRunning )      //按下位置2按键
                {
									  
                    Pos1_to_Pos2();
                }
                
                break;

            //当前处于位置2
            case POS2:  
                
                if(pMotoSys->keyNum == KEY_3 && pMotoSys->motorRunning )          //按下默认位置按键
                {
									  
                    Pos2_to_Default();
                }
                else if(pMotoSys->keyNum == KEY_1 && pMotoSys->motorRunning )     //按下位置1按键
                {
									  
                    Pos2_to_Pos1();
                }
                
                break;

            default:
                break;
        }
    }   
    
}

void Motor_ActionTest(void)
{
	  pMotoSys->currPos = 1U;
    pMotoSys->keyNum = Key_Scan();
			  
	switch (pMotoSys->keyNum)
	{
		case KEY_1:   /* KEY1 ->  */
			if (pMotoSys->currPos == 1U )
			{
				  Motor_TestPWM();			
			}
			else if (pMotoSys->currPos == 2U)
			{
								
			}
			break;

		case KEY_2:   /* KEY2 ->  */
			if (pMotoSys->currPos == 1U)
			{
			    Motor_TestFull();				
			}
			else if (pMotoSys->currPos == 2U)
			{
								
			}
			break;

		case KEY_3:   /* KEY3 ->  */
			if (pMotoSys->currPos == 0U)
			{
								
			}
			else if (pMotoSys->currPos == 1U)
			{
				  Motor_Test();
			}
			break;

		default:
			break;
	 }

}

