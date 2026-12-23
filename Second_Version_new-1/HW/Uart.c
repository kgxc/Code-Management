/*
 * Uart.c
 * 串口打印程序实现
 *
 * 引脚分配：
 *   UART1_RX -> PTC6
 *   UART1_TX -> PTC7
 *
 * 说明：
 *   硬件初始化（UART_DRV_Init 实例 1，115200 8N1，中断驱动；
 *   PTC6/PTC7 引脚 mux）已在 Board_Init() 中完成。
 *   本模块提供应用层打印 / 收发 API，发送使用 Polling 方式，简单可靠。
 */
#include "Uart.h"
#include "sdk_project_config.h"
#include <stdarg.h>
#include <stdio.h>

void UART_Init(void)
{
    /* 硬件层初始化已在 Board_Init() 中完成，此处无需重复 */
}

void UART_SendByte(uint8_t byte)
{
    (void)UART_DRV_SendDataPolling(UART_INSTANCE, &byte, 1U);
}

void UART_SendData(const uint8_t *data, uint32_t len)
{
    if ((data != NULL) && (len > 0U))
    {
        (void)UART_DRV_SendDataPolling(UART_INSTANCE, data, len);
    }
}

void UART_SendString(const char *str)
{
    uint32_t len;

    if (str == NULL)
    {
        return;
    }

    len = 0U;
    while (str[len] != '\0')
    {
        len++;
    }

    if (len > 0U)
    {
        (void)UART_DRV_SendDataPolling(UART_INSTANCE, (const uint8_t *)str, len);
    }
}

void UART_Printf(const char *fmt, ...)
{
    static char buf[UART_PRINTF_BUF_SIZE];   /* 静态缓冲，避免占用栈（不可在 ISR 中调用） */
    va_list args;
    int len;

    if (fmt == NULL)
    {
        return;
    }

    va_start(args, fmt);
    len = vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    if (len > 0)
    {
        /* vsnprintf 返回值不含 NUL；截断时只发送可写入的数据，排除末尾 NUL */
        if (len > (int)(sizeof(buf) - 1U))
        {
            len = (int)(sizeof(buf) - 1U);
        }
        (void)UART_DRV_SendDataPolling(UART_INSTANCE, (const uint8_t *)buf, (uint32_t)len);
    }
}

bool UART_ReceiveByte(uint8_t *byte, uint32_t timeout)
{
    status_t status;

    if (byte == NULL)
    {
        return false;
    }

    status = UART_DRV_ReceiveDataBlocking(UART_INSTANCE, byte, 1U, timeout);
    return (status == STATUS_SUCCESS);
}

bool UART_ReceiveData(uint8_t *buf, uint32_t len, uint32_t timeout)
{
    status_t status;

    if ((buf == NULL) || (len == 0U))
    {
        return false;
    }

    status = UART_DRV_ReceiveDataBlocking(UART_INSTANCE, buf, len, timeout);
    return (status == STATUS_SUCCESS);
}
