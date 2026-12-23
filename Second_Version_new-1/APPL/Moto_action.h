#ifndef __MOTO_ACTION_H__
#define __MOTO_ACTION_H__

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
    DEFAULT = 1,
    POS1 = 2,
    POS2 = 3,
}ModulePos_t;

typedef enum
{
    MOTOR_STOP = 0,
    MOTOR_BUSY = 1,
}MotorState_t;

typedef enum
{    
    STEP1     = 0,
    STEP2     = 1,
    STEP3     = 2,
    STEP_NONE = 3,

}Step_t;

void SYS_Start_Default(void);   
void Default_to_Pos1(void);
void Pos1_to_Default(void);
void Pos1_to_Pos2(void);
void Default_to_Pos2(void);
void Pos2_to_Default(void);
void Pos2_to_Pos1(void);
void Motor_TestDir(void);
void Motor_TestPWM(void);
void Motor_Test(void);
void Motor_TestFull(void);
void callback2(void);

#endif /* __MOTO_ACTION_H__ */
