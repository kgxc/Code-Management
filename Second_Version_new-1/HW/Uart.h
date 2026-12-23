/*
 * Uart.h
 * 串口打印程序接口
 *
 * 引脚分配：
 *   UART1_RX -> PTC6
 *   UART1_TX -> PTC7
 *
 * 说明：
 *   硬件初始化（UART_DRV_Init + 引脚 mux）已在 Board_Init() 中完成，
 *   本模块在其之上提供应用层打印 / 收发 API。
 */
#ifndef __UART_H__
#define __UART_H__

#include <stdint.h>
#include <stdbool.h>

/* UART 实例号：PTC6/PTC7 对应 UART1 */
#define UART_INSTANCE           (1U)

/* Printf 内部缓冲区大小（字节） */
#define UART_PRINTF_BUF_SIZE    (128U)

/*!
 * @brief 串口初始化（应用层）。
 *         硬件层 UART_DRV_Init 已在 Board_Init() 中完成，本函数为占位接口，
 *         保持模块自洽性，可在 main 中显式调用。
 */
void UART_Init(void);

/*!
 * @brief 发送单个字节（阻塞直到发送完成）。
 */
void UART_SendByte(uint8_t byte);

/*!
 * @brief 发送数据缓冲区（阻塞）。
 */
void UART_SendData(const uint8_t *data, uint32_t len);

/*!
 * @brief 发送以 '\0' 结尾的字符串（阻塞）。
 */
void UART_SendString(const char *str);

/*!
 * @brief printf 风格格式化打印（阻塞）。
 *        内部使用 vsnprintf，缓冲区大小为 UART_PRINTF_BUF_SIZE（静态缓冲，
 *        不可在中断中调用）。
 *        示例：UART_Printf("Vbat=%d mV\r\n", mv);
 * @note  当前工程启用 Microlib，不支持 %f 浮点格式化；如需打印电压等
 *        浮点值，请先放大为整数（如 mV）再用 %d 打印。
 */
void UART_Printf(const char *fmt, ...);

/*!
 * @brief 阻塞接收单个字节。
 * @param byte     接收缓冲
 * @param timeout  超时（ms）
 * @return true=成功收到 1 字节，false=超时
 */
bool UART_ReceiveByte(uint8_t *byte, uint32_t timeout);

/*!
 * @brief 阻塞接收多个字节。
 * @param buf      接收缓冲
 * @param len      期望接收的字节数
 * @param timeout  超时（ms）
 * @return true=成功接收 len 字节，false=超时或出错
 */
bool UART_ReceiveData(uint8_t *buf, uint32_t len, uint32_t timeout);

#endif /* __UART_H__ */
