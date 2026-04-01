/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    usart.h
  * @brief   UART + DMA driver with variable-length data support
  ******************************************************************************
  */
/* USER CODE END Header */
#ifndef __USART_H__
#define __USART_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include <stdbool.h>
#include <string.h>

/* 接收缓冲区大小，可根据需要调整 */
#define UART_RX_BUF_SIZE    512
#define UART_TX_BUF_SIZE    512

/* DMA最大单次传输长度 (0xFFFF = 65535) */
#define DMA_MAX_SIZE        0xFFFFU

extern UART_HandleTypeDef huart1;
extern DMA_HandleTypeDef hdma_usart1_tx;
extern DMA_HandleTypeDef hdma_usart1_rx;

/* 接收管理结构体 */
typedef struct {
    uint8_t  buffer[UART_RX_BUF_SIZE];  /* 循环接收缓冲区 */
    volatile uint16_t writeIndex;       /* DMA当前写入位置 */
    volatile uint16_t readIndex;        /* 用户读取位置 */
    volatile uint16_t rxCount;          /* 当前接收到的数据量 */
    volatile bool     idleFlag;         /* 空闲中断标志 */
    volatile bool     rxComplete;       /* 接收完成标志 */
} UART_RxManager_t;

void MX_USART1_UART_Init(void);

/* 阻塞式收发 */
HAL_StatusTypeDef UART1_Transmit(const uint8_t *pData, uint16_t Size, uint32_t Timeout);
HAL_StatusTypeDef UART1_Receive(uint8_t *pData, uint16_t Size, uint32_t Timeout);

/* DMA方式收发 - 支持任意长度 */
HAL_StatusTypeDef UART1_Transmit_DMA(const uint8_t *pData, uint16_t Size);
HAL_StatusTypeDef UART1_Receive_DMA(uint8_t *pData, uint16_t Size);

/* 中断方式收发 */
HAL_StatusTypeDef UART1_Transmit_IT(const uint8_t *pData, uint16_t Size);
HAL_StatusTypeDef UART1_Receive_IT(uint8_t *pData, uint16_t Size);

/* 不定长接收功能 */
void UART1_StartIdleReceive(void);
uint16_t UART1_GetRxData(uint8_t *pBuf, uint16_t BufSize);
uint16_t UART1_GetRxCount(void);
void UART1_ClearRxBuffer(void);
bool UART1_IsRxIdle(void);

/* DMA传输状态查询 */
bool UART1_IsTxComplete(void);
bool UART1_IsRxComplete(void);
void UART1_WaitTxComplete(uint32_t Timeout);

/* 中断回调处理 */
void UART1_IRQHandler(void);
void UART1_DMA_TX_IRQHandler(void);
void UART1_DMA_RX_IRQHandler(void);

#ifdef __cplusplus
}
#endif

#endif /* __USART_H__ */

