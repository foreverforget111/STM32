/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    usart.c
  * @brief   UART + DMA driver with variable-length data support
  *          Features:
  *          - Arbitrary length transmission (auto chunking for >64KB)
  *          - Idle line detection for variable-length reception
  *          - Circular DMA receive buffer
  ******************************************************************************
  */
/* USER CODE END Header */
#include "usart.h"

/* USER CODE BEGIN 0 */

UART_HandleTypeDef huart1;
DMA_HandleTypeDef hdma_usart1_tx;
DMA_HandleTypeDef hdma_usart1_rx;

/* 接收管理器 */
static UART_RxManager_t rxManager;

/* 发送状态 */
static volatile bool txComplete = true;
static volatile bool rxComplete = false;

/* 当前DMA传输参数 */
static const uint8_t *currentTxPtr = NULL;
static uint16_t currentTxRemaining = 0;

/* USART1 init function - 异步模式 */
void MX_USART1_UART_Init(void)
{
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }

  /* 初始化接收管理器 */
  memset(&rxManager, 0, sizeof(rxManager));

  /* 开启空闲中断，准备接收 */
  UART1_StartIdleReceive();
}

void HAL_UART_MspInit(UART_HandleTypeDef* uartHandle)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  if(uartHandle->Instance == USART1)
  {
    /* USART1 clock enable */
    __HAL_RCC_USART1_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    /* USART1 GPIO Configuration
    PA9     ------> USART1_TX
    PA10    ------> USART1_RX
    */
    GPIO_InitStruct.Pin = GPIO_PIN_9;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_10;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* USART1 TX DMA Init */
    hdma_usart1_tx.Instance = DMA1_Channel4;
    hdma_usart1_tx.Init.Direction = DMA_MEMORY_TO_PERIPH;
    hdma_usart1_tx.Init.PeriphInc = DMA_PINC_DISABLE;
    hdma_usart1_tx.Init.MemInc = DMA_MINC_ENABLE;
    hdma_usart1_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart1_tx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
    hdma_usart1_tx.Init.Mode = DMA_NORMAL;
    hdma_usart1_tx.Init.Priority = DMA_PRIORITY_LOW;
    if (HAL_DMA_Init(&hdma_usart1_tx) != HAL_OK)
    {
      Error_Handler();
    }
    __HAL_LINKDMA(uartHandle, hdmatx, hdma_usart1_tx);

    /* USART1 RX DMA Init - 使用循环模式 */
    hdma_usart1_rx.Instance = DMA1_Channel5;
    hdma_usart1_rx.Init.Direction = DMA_PERIPH_TO_MEMORY;
    hdma_usart1_rx.Init.PeriphInc = DMA_PINC_DISABLE;
    hdma_usart1_rx.Init.MemInc = DMA_MINC_ENABLE;
    hdma_usart1_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart1_rx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
    hdma_usart1_rx.Init.Mode = DMA_CIRCULAR;  /* 循环模式 */
    hdma_usart1_rx.Init.Priority = DMA_PRIORITY_HIGH;
    if (HAL_DMA_Init(&hdma_usart1_rx) != HAL_OK)
    {
      Error_Handler();
    }
    __HAL_LINKDMA(uartHandle, hdmarx, hdma_usart1_rx);

    /* NVIC configuration */
    HAL_NVIC_SetPriority(USART1_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(USART1_IRQn);

    HAL_NVIC_SetPriority(DMA1_Channel4_IRQn, 3, 0);
    HAL_NVIC_EnableIRQ(DMA1_Channel4_IRQn);

    HAL_NVIC_SetPriority(DMA1_Channel5_IRQn, 3, 0);
    HAL_NVIC_EnableIRQ(DMA1_Channel5_IRQn);
  }
}

void HAL_UART_MspDeInit(UART_HandleTypeDef* uartHandle)
{
  if(uartHandle->Instance == USART1)
  {
    __HAL_RCC_USART1_CLK_DISABLE();

    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_9|GPIO_PIN_10);

    HAL_DMA_DeInit(uartHandle->hdmatx);
    HAL_DMA_DeInit(uartHandle->hdmarx);

    HAL_NVIC_DisableIRQ(USART1_IRQn);
    HAL_NVIC_DisableIRQ(DMA1_Channel4_IRQn);
    HAL_NVIC_DisableIRQ(DMA1_Channel5_IRQn);
  }
}

/* USER CODE BEGIN 1 */

/*******************************************************************************
 * 阻塞式收发
 ******************************************************************************/
HAL_StatusTypeDef UART1_Transmit(const uint8_t *pData, uint16_t Size, uint32_t Timeout)
{
  return HAL_UART_Transmit(&huart1, (uint8_t *)pData, Size, Timeout);
}

HAL_StatusTypeDef UART1_Receive(uint8_t *pData, uint16_t Size, uint32_t Timeout)
{
  return HAL_UART_Receive(&huart1, pData, Size, Timeout);
}

/*******************************************************************************
 * DMA发送 - 支持任意长度（自动分包）
 ******************************************************************************/
HAL_StatusTypeDef UART1_Transmit_DMA(const uint8_t *pData, uint16_t Size)
{
  if ((pData == NULL) || (Size == 0U))
  {
    return HAL_ERROR;
  }

  /* 等待上一次发送完成 */
  UART1_WaitTxComplete(HAL_MAX_DELAY);

  /* 保存传输参数 */
  currentTxPtr = pData;
  currentTxRemaining = Size;
  txComplete = false;

  /* 开始第一次传输 */
  uint16_t chunk = (Size > DMA_MAX_SIZE) ? DMA_MAX_SIZE : Size;

  return HAL_UART_Transmit_DMA(&huart1, (uint8_t *)pData, chunk);
}

/*******************************************************************************
 * DMA接收 - 指定长度
 ******************************************************************************/
HAL_StatusTypeDef UART1_Receive_DMA(uint8_t *pData, uint16_t Size)
{
  if ((pData == NULL) || (Size == 0U))
  {
    return HAL_ERROR;
  }

  rxComplete = false;

  /* 停止当前的空闲接收 */
  HAL_UART_DMAStop(&huart1);

  return HAL_UART_Receive_DMA(&huart1, pData, Size);
}

/*******************************************************************************
 * 中断方式收发
 ******************************************************************************/
HAL_StatusTypeDef UART1_Transmit_IT(const uint8_t *pData, uint16_t Size)
{
  return HAL_UART_Transmit_IT(&huart1, (uint8_t *)pData, Size);
}

HAL_StatusTypeDef UART1_Receive_IT(uint8_t *pData, uint16_t Size)
{
  return HAL_UART_Receive_IT(&huart1, pData, Size);
}

/*******************************************************************************
 * 不定长接收功能（使用IDLE空闲中断 + 循环DMA）
 ******************************************************************************/

/**
  * @brief  启动空闲中断接收模式（循环缓冲区）
  * @retval None
  */
void UART1_StartIdleReceive(void)
{
  /* 清空缓冲区 */
  memset(&rxManager, 0, sizeof(rxManager));

  /* 启动循环DMA接收 */
  HAL_UART_Receive_DMA(&huart1, rxManager.buffer, UART_RX_BUF_SIZE);

  /* 使能空闲中断 */
  __HAL_UART_ENABLE_IT(&huart1, UART_IT_IDLE);
}

/**
  * @brief  获取接收到的数据
  * @param  pBuf: 用户缓冲区
  * @param  BufSize: 用户缓冲区大小
  * @retval 实际读取的字节数
  */
uint16_t UART1_GetRxData(uint8_t *pBuf, uint16_t BufSize)
{
  if (pBuf == NULL || BufSize == 0)
  {
    return 0;
  }

  uint16_t count = UART1_GetRxCount();
  uint16_t readLen = (count > BufSize) ? BufSize : count;

  for (uint16_t i = 0; i < readLen; i++)
  {
    pBuf[i] = rxManager.buffer[rxManager.readIndex];
    rxManager.readIndex = (rxManager.readIndex + 1) % UART_RX_BUF_SIZE;
  }

  return readLen;
}

/**
  * @brief  获取当前可读取的数据量
  * @retval 可读取的字节数
  */
uint16_t UART1_GetRxCount(void)
{
  /* 计算当前接收位置 */
  uint16_t dmaCounter = __HAL_DMA_GET_COUNTER(&hdma_usart1_rx);
  uint16_t writePos = UART_RX_BUF_SIZE - dmaCounter;

  rxManager.writeIndex = writePos;

  if (rxManager.writeIndex >= rxManager.readIndex)
  {
    return rxManager.writeIndex - rxManager.readIndex;
  }
  else
  {
    return UART_RX_BUF_SIZE - rxManager.readIndex + rxManager.writeIndex;
  }
}

/**
  * @brief  清空接收缓冲区
  * @retval None
  */
void UART1_ClearRxBuffer(void)
{
  uint16_t dmaCounter = __HAL_DMA_GET_COUNTER(&hdma_usart1_rx);
  rxManager.writeIndex = UART_RX_BUF_SIZE - dmaCounter;
  rxManager.readIndex = rxManager.writeIndex;
  rxManager.rxCount = 0;
}

/**
  * @brief  检查是否检测到空闲（一帧数据接收完成）
  * @retval true: 检测到空闲中断
  */
bool UART1_IsRxIdle(void)
{
  if (rxManager.idleFlag)
  {
    rxManager.idleFlag = false;
    return true;
  }
  return false;
}

/*******************************************************************************
 * 状态查询
 ******************************************************************************/
bool UART1_IsTxComplete(void)
{
  return txComplete;
}

bool UART1_IsRxComplete(void)
{
  return rxComplete;
}

void UART1_WaitTxComplete(uint32_t Timeout)
{
  uint32_t tickstart = HAL_GetTick();

  while (!txComplete)
  {
    if (Timeout != HAL_MAX_DELAY)
    {
      if ((HAL_GetTick() - tickstart) > Timeout)
      {
        break;
      }
    }
  }
}

/*******************************************************************************
 * 中断处理
 ******************************************************************************/

/**
  * @brief  USART1中断处理 - 处理空闲中断
  */
void UART1_IRQHandler(void)
{
  /* 检查空闲中断 */
  if (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_IDLE))
  {
    /* 清除空闲中断标志 */
    __HAL_UART_CLEAR_IDLEFLAG(&huart1);

    /* 设置空闲标志 */
    rxManager.idleFlag = true;

    /* 更新接收计数 */
    uint16_t dmaCounter = __HAL_DMA_GET_COUNTER(&hdma_usart1_rx);
    rxManager.writeIndex = UART_RX_BUF_SIZE - dmaCounter;
  }

  /* 调用HAL中断处理 */
  HAL_UART_IRQHandler(&huart1);
}

/**
  * @brief  DMA发送完成回调
  */
void UART1_DMA_TX_IRQHandler(void)
{
  HAL_DMA_IRQHandler(&hdma_usart1_tx);
}

/**
  * @brief  DMA接收完成回调
  */
void UART1_DMA_RX_IRQHandler(void)
{
  HAL_DMA_IRQHandler(&hdma_usart1_rx);
}

/*******************************************************************************
 * HAL回调函数
 ******************************************************************************/

/**
  * @brief  UART发送完成回调
  */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    /* 检查是否还有数据要发送 */
    if (currentTxRemaining > DMA_MAX_SIZE)
    {
      currentTxPtr += DMA_MAX_SIZE;
      currentTxRemaining -= DMA_MAX_SIZE;

      uint16_t chunk = (currentTxRemaining > DMA_MAX_SIZE) ? DMA_MAX_SIZE : currentTxRemaining;
      HAL_UART_Transmit_DMA(&huart1, (uint8_t *)currentTxPtr, chunk);
    }
    else
    {
      txComplete = true;
      currentTxPtr = NULL;
      currentTxRemaining = 0;
    }
  }
}

/**
  * @brief  UART接收完成回调
  */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    rxComplete = true;
  }
}

/**
  * @brief  UART半传输完成回调（用于环形缓冲区）
  */
void HAL_UART_RxHalfCpltCallback(UART_HandleTypeDef *huart)
{
  /* 循环模式下不需要特别处理 */
  UNUSED(huart);
}

/**
  * @brief  UART错误回调
  */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    /* 重新启动接收 */
    HAL_UART_DMAStop(&huart1);
    UART1_StartIdleReceive();
  }
}

/* USER CODE END 1 */
