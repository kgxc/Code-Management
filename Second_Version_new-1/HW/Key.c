#include "Key.h"
#include "UART.h"
#include "MotoSys.h"

/* 按键硬件定义 */
typedef struct
{
    GPIO_Type *base;  /* GPIO端口 */
    uint32_t   pin;   /* 引脚号 */
} key_hw_t;

/* 按键消抖状态机 */
typedef enum
{
    KEY_STATE_RELEASE = 0,     /* 稳定释放 */
    KEY_STATE_DEBOUNCE_PRESS,  /* 按下消抖中 */
    KEY_STATE_PRESS,           /* 稳定按下 */
    KEY_STATE_DEBOUNCE_REL     /* 释放消抖中 */
} key_state_t;

typedef struct
{
    key_state_t state;
    uint8_t     counter;
} key_fsm_t;


/* 按键引脚映射，下标i对应键值(i+1) */
static const key_hw_t s_key_hw[KEY_COUNT] =
{
    { GPIOD, 7U },  /* KEY1 = PTD7 位置1*/
    { GPIOD, 6U },  /* KEY2 = PTD6 位置2*/
    { GPIOD, 5U },  /* KEY3 = PTD5 默认位置*/
};

static key_fsm_t s_key_fsm[KEY_COUNT];

/* 新实现：简单消抖计数变量，不使用状态机 */
static uint8_t s_key_counter[KEY_COUNT];  /* 连续读到按下电平的次数 */
static uint8_t s_key_pressed[KEY_COUNT];  /* 按键已确认按下标志 */
static volatile uint8_t s_key_value = KEY_NONE;

void Key_Init(void)
{
    uint8_t i;


    for (i = 0U; i < KEY_COUNT; ++i)
    {
        s_key_fsm[i].state   = KEY_STATE_RELEASE;
        s_key_fsm[i].counter = 0U;
    }
    s_key_value = KEY_NONE;

    /* 新实现：清零消抖计数和按下标志 */
    for (i = 0U; i < KEY_COUNT; ++i)
    {
        s_key_counter[i] = 0U;
        s_key_pressed[i] = 0U;
    }
    s_key_value = KEY_NONE;
}

/* 读取引脚原始状态，按下(低电平)返回1 */
static uint8_t Key_ReadRaw(uint8_t idx)
{
    pins_level_type_t level = PINS_DRV_ReadPin(s_key_hw[idx].base,
                                              (pins_channel_type_t)s_key_hw[idx].pin);
    return (level == 0U) ? 1U : 0U;
}

uint8_t Key_Scan(void)
{

    uint8_t i;
    uint8_t detected = KEY_NONE;
    uint8_t pressed;

    for (i = 0U; i < KEY_COUNT; ++i)
    {
        pressed = Key_ReadRaw(i);

        switch (s_key_fsm[i].state)
        {
        case KEY_STATE_RELEASE:

            if (pressed != 0U)
            {
                s_key_fsm[i].state   = KEY_STATE_DEBOUNCE_PRESS;
                s_key_fsm[i].counter = 0U;
            }
            break;

        case KEY_STATE_DEBOUNCE_PRESS:

            if (pressed != 0U)
            {
                ++s_key_fsm[i].counter;
                if (s_key_fsm[i].counter >= KEY_DEBOUNCE_TICKS)
                {
                    s_key_fsm[i].state = KEY_STATE_PRESS;
                    /* 按下边沿确认，本次扫描返回键值 */
									  if( (pMotoSys->motorRunning == 0U) && (pMotoSys->keyNum != i+1) )
										{
										    pMotoSys->keyNum = (uint8_t)(i + 1U);
											  pMotoSys->motorRunning = 1U;
										}
                    detected      = (uint8_t)(i + 1U);
                    s_key_value   = (uint8_t)(i + 1U);
                    
                }
            }
            else
            {
                /* 按下消抖期间的抖动，回到释放态 */
                s_key_fsm[i].state = KEY_STATE_RELEASE;
            }
            break;

        case KEY_STATE_PRESS:
            if (pressed == 0U)
            {
                s_key_fsm[i].state   = KEY_STATE_DEBOUNCE_REL;
                s_key_fsm[i].counter = 0U;
            }
            break;

        case KEY_STATE_DEBOUNCE_REL:
            if (pressed == 0U)
            {
                ++s_key_fsm[i].counter;
                if (s_key_fsm[i].counter >= KEY_DEBOUNCE_TICKS)
                {
                    s_key_fsm[i].state = KEY_STATE_RELEASE;
                }
            }
            else
            {
                /* 释放消抖期间的抖动，回到按下态 */
                s_key_fsm[i].state = KEY_STATE_PRESS;
            }
            break;

        default:
            s_key_fsm[i].state   = KEY_STATE_RELEASE;
            s_key_fsm[i].counter = 0U;
            break;
        }
    }

    return detected;
}

uint8_t Key_GetValue(void)
{
    uint8_t v = s_key_value;
    s_key_value = KEY_NONE;
    return v;
}
