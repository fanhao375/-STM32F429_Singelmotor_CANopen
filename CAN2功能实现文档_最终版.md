# CAN2功能实现文档 - 上位机与MCU通信（最终版）

## 1. 文档概述

基于STM32F429ZET6的CAN2接口实现与上位机的简化通信协议，采用中断接收缓存、主循环处理、立即应答的设计模式。

### 1.1 系统架构
```
上位机 ←[CAN2:PB5/PB6]→ STM32F429ZET6 ←[CAN1:PB8/PB9]→ 电机驱动器
         (简化协议)        (协议转换)         (CANopen)
```

### 1.2 设计原则
- **中断缓存并应答**: 中断负责接收、缓存和立即应答
- **主循环处理**: 协议解析和数据存储在主循环，单帧处理避免长时间占用
- **立即应答**: 在中断中收到消息立即原样回传确认
- **直接存储**: 数据直接存入全局结构体
- **临界区保护**: 使用中断禁用保护缓冲区操作

## 2. 协议定义

### 2.1 CAN ID定义
```c
// CAN ID定义（按4YZ格式规则）
#define SC_TO_MCU_CONTROL_ID    0x416   // SC→MCU控制指令
#define MCU_TO_SC_RESPONSE_ID   0x561   // MCU→SC应答数据
#define MCU_TO_SC_DATA_ID       0x461   // MCU→SC主动数据

// 响应ID生成规则：4→5，中位末位互换
uint16_t Generate_Response_ID(uint16_t received_id)
{
    uint8_t first_digit = (received_id >> 8) & 0xF;
    uint8_t middle_digit = (received_id >> 4) & 0xF;
    uint8_t last_digit = received_id & 0xF;
    
    if (first_digit == 4) {
        return 0x500 | (last_digit << 4) | middle_digit;
    }
    return 0;
}
```

### 2.2 数据包格式
```c
// CAN数据包标准格式 (8字节)
// Data[0-1]: 协议地址 (大端序)
// Data[2]:   命令类型 (0x10=1字节, 0x1E=2字节, 0x1F=4字节)
// Data[3-7]: 数据内容区域
```

### 2.3 协议地址定义
```c
typedef enum
{
    // 基本控制
    MOTOR_COMMAND = 0,            // RW - 电机控制指令
    MOTOR_MODE = 1,               // RW - 电机工作模式
    MOTOR_STATE = 2,              // RO - 电机运行状态
    
    // 位置控制
    MOTOR_POSITION_TARGET = 3,   // RW - 目标位置 (地址3-6)
    MOTOR_POSITION_ACTUAL = 7,   // RO - 当前位置 (地址7-10)
    
    // 速度控制
    MOTOR_VELOCITY_TARGET = 11,  // RW - 目标速度 (地址11-12)
    MOTOR_VELOCITY_ACTUAL = 13,  // RO - 当前速度 (地址13-14)
    
    // 系统状态
    SYSTEM_STATUS = 15,           // RO - 系统状态
    SYSTEM_ERROR = 16            // RO - 系统错误代码 (地址16-17)
    
} Protocol_Address_t;
```

### 2.4 协议数据结构
```c
#pragma pack(1)
typedef struct
{
    // 基本控制指令 (地址0-2)
    uint8_t  Motor_Command;             // 地址0
    uint8_t  Motor_Mode;                // 地址1
    uint8_t  Motor_State;               // 地址2
    
    // 位置控制 (地址3-10)
    int32_t  Motor_Position_Target;     // 地址3-6 (单位: mm*100)
    int32_t  Motor_Position_Actual;     // 地址7-10 (单位: mm*100)
    
    // 速度控制 (地址11-14)
    int16_t  Motor_Velocity_Target;     // 地址11-12 (单位: mm/min)
    int16_t  Motor_Velocity_Actual;     // 地址13-14 (单位: mm/min)
    
    // 系统状态 (地址15-17)
    uint8_t  System_Status;             // 地址15
    uint16_t System_Error;              // 地址16-17
    
} Motor_Protocol_Data_t;
#pragma pack()

// 全局协议数据实例
Motor_Protocol_Data_t Protocol_Data = {0};
```

## 3. 缓冲区设计

```c
// 接收缓冲区大小
#define CAN_RX_BUFFER_SIZE 32

// CAN消息结构
typedef struct {
    CAN_RxHeaderTypeDef header;
    uint8_t data[8];
} CAN_RxMessage_t;

// 环形缓冲区结构
typedef struct {
    CAN_RxMessage_t buffer[CAN_RX_BUFFER_SIZE];
    uint8_t write_index;
    uint8_t read_index;
    uint8_t data_count;
    volatile uint8_t new_data_flag;
    uint32_t overflow_count;
} CAN_RxBuffer_t;

// 全局缓冲区实例
CAN_RxBuffer_t CAN_RxBuffer = {0};

// 通信统计
typedef struct {
    uint32_t Message_Process_Count;
    uint32_t Send_Error_Count;
    uint32_t Invalid_Address_Count;
} System_Statistics_t;

System_Statistics_t System_Statistics = {0};
```

## 4. 核心处理流程

### 4.1 中断接收（缓存数据并立即应答）
```c
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    CAN_RxHeaderTypeDef RxHeader;
    uint8_t RxData[8];
    CAN_TxHeaderTypeDef TxHeader;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    
    if (hcan == &hcan2) {
        // 读取CAN消息
        if (HAL_CAN_GetRxMessage(&hcan2, CAN_RX_FIFO0, &RxHeader, RxData) == HAL_OK) {
            // 验证CAN ID
            if (RxHeader.StdId == SC_TO_MCU_CONTROL_ID) {
                // ===== 先缓存数据，确保不丢失 =====
                // 保存到缓冲区
                CAN_RxBuffer.buffer[CAN_RxBuffer.write_index].header = RxHeader;
                memcpy(CAN_RxBuffer.buffer[CAN_RxBuffer.write_index].data, RxData, 8);
                CAN_RxBuffer.write_index = (CAN_RxBuffer.write_index + 1) % CAN_RX_BUFFER_SIZE;
                
                if (CAN_RxBuffer.data_count < CAN_RX_BUFFER_SIZE) {
                    CAN_RxBuffer.data_count++;
                } else {
                    // 缓冲区满，覆盖旧数据
                    CAN_RxBuffer.read_index = (CAN_RxBuffer.read_index + 1) % CAN_RX_BUFFER_SIZE;
                    CAN_RxBuffer.overflow_count++;
                }
                
                CAN_RxBuffer.new_data_flag = 1;
                
                // ===== 缓存成功后，立即应答 =====
                // 生成应答ID
                uint16_t response_id = Generate_Response_ID(RxHeader.StdId);
                
                if (response_id != 0) {
                    // 构建应答帧
                    TxHeader.StdId = response_id;
                    TxHeader.ExtId = 0x00;
                    TxHeader.RTR = CAN_RTR_DATA;
                    TxHeader.IDE = CAN_ID_STD;
                    TxHeader.DLC = RxHeader.DLC;
                    TxHeader.TransmitGlobalTime = DISABLE;
                    
                    // 原数据回传
                    memcpy(TxData, RxData, 8);
                    
                    // 发送应答（确认已缓存）
                    HAL_StatusTypeDef tx_status = HAL_CAN_AddTxMessage(&hcan2, &TxHeader, TxData, &TxMailbox);
                    if (tx_status != HAL_OK) {
                        System_Statistics.Send_Error_Count++;
                    }
                }
            }
        }
    }
}
```

### 4.2 主循环处理（单帧处理缓存）
```c
void CAN_Process_Buffer(void)
{
    CAN_RxMessage_t RxMessage;
    
    // 检查是否有数据
    if (CAN_RxBuffer.data_count == 0) {
        return;
    }
    
    // 临界区：取出一帧数据
    __disable_irq();
    if (CAN_RxBuffer.data_count > 0) {  // 双重检查
        RxMessage = CAN_RxBuffer.buffer[CAN_RxBuffer.read_index];
        CAN_RxBuffer.read_index = (CAN_RxBuffer.read_index + 1) % CAN_RX_BUFFER_SIZE;
        CAN_RxBuffer.data_count--;
        
        // 如果缓冲区空了，清除标志
        if (CAN_RxBuffer.data_count == 0) {
            CAN_RxBuffer.new_data_flag = 0;
        }
        __enable_irq();
        
        // 处理这帧数据（在临界区外）
        CAN_Message_Dispatch(&RxMessage);
    } else {
        __enable_irq();
    }
}
```

### 4.3 消息分发（仅处理业务逻辑）
```c
void CAN_Message_Dispatch(CAN_RxMessage_t* received_msg)
{
    uint16_t protocol_address;
    uint8_t command_type;
    uint8_t* data_payload;
    
    // 1. 识别CAN ID
    if ((received_msg->header.StdId & 0xF00) != 0x400) {
        return; // 不是控制指令
    }
    
    // 2. 解析协议数据（应答已在中断中完成）
    protocol_address = (received_msg->data[0] << 8) | received_msg->data[1];  // 大端序
    command_type = received_msg->data[2];
    data_payload = &received_msg->data[3];
    
    // 3. 直接写入数据
    Protocol_Write_Data(protocol_address, command_type, data_payload);
    
    // 4. 更新统计
    System_Statistics.Message_Process_Count++;
}
```

### 4.4 应答发送（原数据回传）
```c
void CAN_Send_Response(CAN_RxMessage_t* received_msg)
{
    CAN_TxHeaderTypeDef TxHeader;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    uint16_t response_id = Generate_Response_ID(received_msg->header.StdId);
    
    if (response_id == 0) {
        return; // 无需应答
    }
    
    // 构建应答帧
    TxHeader.StdId = response_id;
    TxHeader.ExtId = 0x00;
    TxHeader.RTR = CAN_RTR_DATA;
    TxHeader.IDE = CAN_ID_STD;
    TxHeader.DLC = received_msg->header.DLC;
    TxHeader.TransmitGlobalTime = DISABLE;
    
    // 原样复制数据
    memcpy(TxData, received_msg->data, 8);
    
    // 发送应答
    if (HAL_CAN_AddTxMessage(&hcan2, &TxHeader, TxData, &TxMailbox) != HAL_OK) {
        System_Statistics.Send_Error_Count++;
    }
}
```

### 4.5 数据写入（只存储不处理）
```c
void Protocol_Write_Data(uint16_t address, uint8_t command_type, uint8_t* data_payload)
{
    switch(address)
    {
        /* ========== uint8_t 类型数据 ========== */
        case MOTOR_COMMAND:
            if (command_type == CMD_TYPE_U8) {
                Protocol_Data.Motor_Command = data_payload[0];
            }
            break;
            
        case MOTOR_MODE:
            if (command_type == CMD_TYPE_U8) {
                Protocol_Data.Motor_Mode = data_payload[0];
            }
            break;
            
        case MOTOR_STATE:
            if (command_type == CMD_TYPE_U8) {
                Protocol_Data.Motor_State = data_payload[0];
            }
            break;
            
        /* ========== int32_t 类型数据 ========== */
        case MOTOR_POSITION_TARGET:
            if (command_type == CMD_TYPE_U32) {
                Protocol_Data.Motor_Position_Target = (int32_t)((data_payload[3] << 24) | 
                                                                (data_payload[2] << 16) | 
                                                                (data_payload[1] << 8) | 
                                                                data_payload[0]);  // 小端序
            }
            break;
            
        case MOTOR_POSITION_ACTUAL:
            if (command_type == CMD_TYPE_U32) {
                Protocol_Data.Motor_Position_Actual = (int32_t)((data_payload[3] << 24) | 
                                                                (data_payload[2] << 16) | 
                                                                (data_payload[1] << 8) | 
                                                                data_payload[0]);  // 小端序
            }
            break;
            
        /* ========== int16_t 类型数据 ========== */
        case MOTOR_VELOCITY_TARGET:
            if (command_type == CMD_TYPE_U16) {
                Protocol_Data.Motor_Velocity_Target = (int16_t)((data_payload[1] << 8) | 
                                                                data_payload[0]);  // 小端序
            }
            break;
            
        case MOTOR_VELOCITY_ACTUAL:
            if (command_type == CMD_TYPE_U16) {
                Protocol_Data.Motor_Velocity_Actual = (int16_t)((data_payload[1] << 8) | 
                                                                data_payload[0]);  // 小端序
            }
            break;
            
        /* ========== 系统状态 ========== */
        case SYSTEM_STATUS:
            if (command_type == CMD_TYPE_U8) {
                Protocol_Data.System_Status = data_payload[0];
            }
            break;
            
        case SYSTEM_ERROR:
            if (command_type == CMD_TYPE_U16) {
                Protocol_Data.System_Error = (data_payload[1] << 8) | data_payload[0];  // 小端序
            }
            break;
            
        default:
            System_Statistics.Invalid_Address_Count++;
            break;
    }
}
```

## 5. 主函数集成

```c
int main(void)
{
    // 系统初始化
    HAL_Init();
    SystemClock_Config();
    
    // 初始化所有外设
    MX_GPIO_Init();
    MX_CAN1_Init();
    MX_USART1_UART_Init();
    MX_TIM2_Init();
    MX_CAN2_Init();
    
    // 初始化CAN2协议
    CAN2_Protocol_Init();
    
    // 配置CAN2过滤器
    CAN_FilterTypeDef sFilterConfig;
    sFilterConfig.FilterBank = 14;  // CAN2使用过滤器14-27
    sFilterConfig.FilterMode = CAN_FILTERMODE_IDMASK;
    sFilterConfig.FilterScale = CAN_FILTERSCALE_32BIT;
    sFilterConfig.FilterIdHigh = (0x416 << 5);  // 标准帧ID 0x416需要左移5位
    sFilterConfig.FilterIdLow = 0x0000;
    sFilterConfig.FilterMaskIdHigh = 0xFFE0;  // 精确匹配ID
    sFilterConfig.FilterMaskIdLow = 0x0000;
    sFilterConfig.FilterFIFOAssignment = CAN_RX_FIFO0;
    sFilterConfig.FilterActivation = ENABLE;
    sFilterConfig.SlaveStartFilterBank = 14;  // CAN2起始过滤器
    
    if (HAL_CAN_ConfigFilter(&hcan2, &sFilterConfig) != HAL_OK) {
        Error_Handler();
    }
    
    // 启动CAN2
    if (HAL_CAN_Start(&hcan2) != HAL_OK) {
        Error_Handler();
    }
    
    // 使能CAN2接收中断
    if (HAL_CAN_ActivateNotification(&hcan2, CAN_IT_RX_FIFO0_MSG_PENDING) != HAL_OK) {
        Error_Handler();
    }
    
    while (1) {
        // 持续处理CAN2接收缓冲区（单帧处理）
        CAN_Process_Buffer();
        
        // 其他任务...
    }
}
```

## 6. 通信示例

### 6.1 设置电机模式
```
上位机发送: ID=0x416, Data=[00 01 10 01 00 00 00 00]
           地址0x0001(大端序), 命令0x10, 数据0x01(位置模式)
MCU应答:   ID=0x561, Data=[00 01 10 01 00 00 00 00] (原样回传)

解释：地址1(MOTOR_MODE)的大端序表示为 [00 01]
      Data[0] = 0x00 (地址高字节)
      Data[1] = 0x01 (地址低字节)
```

### 6.2 设置目标位置
```
上位机发送: ID=0x416, Data=[00 03 1F 10 27 00 00]
           地址0x0003(大端序), 命令0x1F, 数据0x00002710(10000=100.00mm,小端序)
MCU应答:   ID=0x561, Data=[00 03 1F 10 27 00 00] (原样回传)

解释：地址3(MOTOR_POSITION_TARGET)的大端序表示为 [00 03]
      数据0x00002710的小端序表示为 [10 27 00 00]
```

## 7. 关键要点

1. **中断缓存并应答**: 中断中完成数据缓存和立即应答，确保响应速度
2. **单帧处理**: 主循环每次只处理一帧数据，避免长时间占用CPU
3. **字节序**: 地址使用大端序，数据使用小端序
4. **直接存储**: 数据直接写入全局结构体，不调用业务函数
5. **临界区保护**: 使用__disable_irq()/__enable_irq()保护缓冲区操作
6. **缓冲区策略**: 采用环形缓冲区，当缓冲区满时覆盖最旧的数据，保证新数据不丢失
7. **错误统计**: 记录发送错误、无效地址等统计信息
8. **命令类型定义**: 使用宏定义CMD_TYPE_U8/U16/U32替代魔法数字

## 8. 文件清单

- `CAN2_Protocol/can2_protocol.h` - 头文件，包含所有定义和声明
- `CAN2_Protocol/can2_protocol.c` - 源文件，包含所有函数实现
- `Core/Src/main.c` - 主程序文件，包含CAN2协议初始化和主循环调用

## 9. 实现细节说明

### 9.1 中断与主循环分工
- **中断**: 快速缓存数据并立即应答，保证实时响应
- **主循环**: 单帧处理业务逻辑，避免中断中处理时间过长

### 9.2 缓冲区设计特点
- **环形缓冲区**: 高效利用内存，避免频繁内存分配
- **覆盖策略**: 缓冲区满时覆盖旧数据，保证新数据优先处理
- **临界区保护**: 防止中断与主循环同时访问缓冲区造成数据混乱

### 9.3 错误处理机制
- **发送错误统计**: 记录CAN发送失败次数
- **无效地址统计**: 记录协议地址错误次数
- **溢出计数**: 记录缓冲区溢出次数

本文档与实际代码实现完全一致，确保通信协议的可靠性和实时性。