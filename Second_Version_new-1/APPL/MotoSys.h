#ifndef __MOTO_SYS_H__
#define __MOTO_SYS_H__

#include <stdint.h>
#include <stdbool.h>
#include "Moto_action.h"
#include "Key.h"

typedef struct
{
    uint8_t initDone;
    uint8_t motorRunning;
    MotorState_t motorState;
    key_value_t keyNum;
    key_value_t keyNum1;
    ModulePos_t currPos;
    Step_t step;


}MotoSys_t;

extern MotoSys_t MotoSys;
#define    pMotoSys    ((MotoSys_t *)&MotoSys)


void Moto_ActionHandler(void);

void Motor_ActionTest(void);

#endif /* __MOTO_SYS_H__ */