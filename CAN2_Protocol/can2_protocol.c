/**
 * @file can2_protocol.c
 * @brief CAN2通信协议源文件 - 上位机与MCU通信
 * @version 1.0
 * @date 2024
 */

#include "can2_protocol.h"
#include "can1_protocol.h"  // 引入事件标志功能

/* ========== 全局变量定义 ========== */
extern CAN_HandleTypeDef hcan2;                /* CAN2句柄 (在can.c中定义) */
CAN_RxBuffer_t CAN_RxBuffer = {0};            /* 接收缓冲区 */
Motor_Protocol_Data_t Protocol_Data = {0};    /* 协议数据结构 */
System_Statistics_t System_Statistics = {0};  /* 通信统计 */

/**
 * @brief CAN2协议初始化
 * @param None
 * @retval HAL_StatusTypeDef
 */
HAL_StatusTypeDef CAN2_Protocol_Init(void)
{
    /* 清空缓冲区 */
    memset(&CAN_RxBuffer, 0, sizeof(CAN_RxBuffer));
    
    /* 清空协议数据 */
    memset(&Protocol_Data, 0, sizeof(Protocol_Data));
    
    /* 清空统计数据 */
    memset(&System_Statistics, 0, sizeof(System_Statistics));
    
    /* 设置初始状态 */
    Protocol_Data.Motor_State = STATE_STOPPED;
    Protocol_Data.System_Status = SYS_INITIALIZING;
    
    return HAL_OK;
}

/**
 * @brief CAN接收中断回调函数
 * @param hcan: CAN句柄
 * @retval None
 * @note 只缓存数据，应答在主循环处理后进行
 */
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    if (hcan == &hcan1) {
        // 处理CAN1接收
        extern void CAN1_RxFifo0_Handler(CAN_HandleTypeDef *hcan);
        CAN1_RxFifo0_Handler(hcan);
    } 
    else if (hcan == &hcan2) {
        // 处理CAN2接收
        CAN_RxHeaderTypeDef RxHeader;
        uint8_t RxData[8];
        /* 统计：中断进入次数 */
        System_Statistics.IRQ_Entry_Count++;
        
        /* 读取CAN消息 */
        if (HAL_CAN_GetRxMessage(&hcan2, CAN_RX_FIFO0, &RxHeader, RxData) == HAL_OK) {
            /* 统计：接收到消息 */
            System_Statistics.Message_Received_Count++;
            
            /* 验证CAN ID - 过滤不需要的消息 */
            if (RxHeader.StdId == SC_TO_MCU_CONTROL_ID) {
                /* 保存到缓冲区 */
                CAN_RxBuffer.buffer[CAN_RxBuffer.write_index].header = RxHeader;
                memcpy(CAN_RxBuffer.buffer[CAN_RxBuffer.write_index].data, RxData, 8);
                CAN_RxBuffer.write_index = (CAN_RxBuffer.write_index + 1) % CAN_RX_BUFFER_SIZE;
                
                if (CAN_RxBuffer.data_count < CAN_RX_BUFFER_SIZE) {
                    CAN_RxBuffer.data_count++;
                    /* 统计：缓存成功 */
                    System_Statistics.Message_Cached_Count++;
                } else {
                    /* 缓冲区满，覆盖旧数据 */
                    CAN_RxBuffer.read_index = (CAN_RxBuffer.read_index + 1) % CAN_RX_BUFFER_SIZE;
                    CAN_RxBuffer.overflow_count++;
                    /* 统计：缓冲区溢出 */
                    System_Statistics.Buffer_Overflow_Count++;
                }
                
                CAN_RxBuffer.new_data_flag = 1;
            } else {
                /* 统计：ID不匹配，被过滤 */
                System_Statistics.Message_Filtered_Count++;
            }
        } else {
            /* 读取失败，可能是FIFO溢出 */
            System_Statistics.FIFO_Overrun_Count++;
        }
    }
}

/**
 * @brief 主循环中处理缓存数据
 * @param None
 * @retval None
 * @note 单帧处理，避免长时间占用
 */
void CAN_Process_Buffer(void)
{
    CAN_RxMessage_t RxMessage;
    
    /* 检查是否有数据 */
    if (CAN_RxBuffer.data_count == 0) {
        return;
    }
    
    /* 临界区：取出一帧数据 */
    __disable_irq();
    if (CAN_RxBuffer.data_count > 0) {  /* 双重检查 */
        RxMessage = CAN_RxBuffer.buffer[CAN_RxBuffer.read_index];
        CAN_RxBuffer.read_index = (CAN_RxBuffer.read_index + 1) % CAN_RX_BUFFER_SIZE;
        CAN_RxBuffer.data_count--;
        
        /* 如果缓冲区空了，清除标志 */
        if (CAN_RxBuffer.data_count == 0) {
            CAN_RxBuffer.new_data_flag = 0;
        }
        __enable_irq();
        
        /* 处理这帧数据（在临界区外） */
        CAN_Message_Dispatch(&RxMessage);
    } else {
        __enable_irq();
    }
}

/**
 * @brief CAN消息调度处理
 * @param received_msg: 接收到的CAN消息
 * @retval None
 * @note 处理业务逻辑并发送应答
 */
void CAN_Message_Dispatch(CAN_RxMessage_t* received_msg)
{
    uint16_t protocol_address;
    uint8_t command_type;
    uint8_t* data_payload;
    
    /* 统计：进入解析函数 */
    System_Statistics.Message_Parse_Count++;
    
    /* 1. 识别CAN ID */
    if ((received_msg->header.StdId & 0xF00) != 0x400) {
        return; /* 不是控制指令 */
    }
    
    /* 2. 解析协议数据 */
    protocol_address = (received_msg->data[0] << 8) | received_msg->data[1];  /* 大端序 */
    command_type = received_msg->data[2];
    data_payload = &received_msg->data[3];
    
    /* 3. 直接写入数据 */
    Protocol_Write_Data(protocol_address, command_type, data_payload);
    
    /* 4. 发送应答（证明已收到并处理） */
    CAN_Send_Response(received_msg);
    
    /* 5. 更新统计 */
    System_Statistics.Message_Process_Count++;
}

/**
 * @brief 发送CAN应答消息
 * @param received_msg: 接收到的原始消息
 * @retval None
 * @note 原数据回传
 */
void CAN_Send_Response(CAN_RxMessage_t* received_msg)
{
    CAN_TxHeaderTypeDef TxHeader;
    uint8_t TxData[8];
    uint32_t TxMailbox;
    uint16_t response_id;
    
    /* 生成响应ID */
    response_id = Generate_Response_ID(received_msg->header.StdId);
    
    if (response_id == 0) {
        return; /* 无需应答 */
    }
    
    /* 构建应答帧头 */
    TxHeader.StdId = response_id;
    TxHeader.ExtId = 0x00;
    TxHeader.RTR = CAN_RTR_DATA;
    TxHeader.IDE = CAN_ID_STD;
    TxHeader.DLC = received_msg->header.DLC;
    TxHeader.TransmitGlobalTime = DISABLE;
    
    /* 原样复制数据 */
    memcpy(TxData, received_msg->data, 8);
    
    /* 发送应答 */
    if (HAL_CAN_AddTxMessage(&hcan2, &TxHeader, TxData, &TxMailbox) == HAL_OK) {
        /* 统计：应答发送成功 */
        System_Statistics.Message_Response_Count++;
    } else {
        /* 统计：发送失败 */
        System_Statistics.Send_Error_Count++;
    }
}

/**
 * @brief 生成响应ID
 * @param received_id: 接收到的CAN ID
 * @retval 响应ID
 * @note 规则：4→5，中位末位互换
 */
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

/**
 * @brief 协议数据写入函数（集成事件标志版）
 * @param address: 协议地址
 * @param command_type: 命令类型
 * @param data_payload: 数据负载
 * @retval None
 * @note 直接操作全局结构体，并设置相应的事件标志
 */
void Protocol_Write_Data(uint16_t address, uint8_t command_type, uint8_t* data_payload)
{
    uint32_t data_value = 0;
    
    switch(address)
    {
        /* ========== uint8_t 类型数据 ========== */
        case MOTOR_COMMAND:
            if (command_type == CMD_TYPE_U8) {
                data_value = data_payload[0];
                // 直接调用CAN1事件标志设置函数
                CAN2_Set_Protocol_Change_Flag(address, data_value);
            }
            break;
            
        case MOTOR_MODE:
            if (command_type == CMD_TYPE_U8) {
                data_value = data_payload[0];
                CAN2_Set_Protocol_Change_Flag(address, data_value);
            }
            break;
            
        case MOTOR_STATE:
            if (command_type == CMD_TYPE_U8) {
                Protocol_Data.Motor_State = data_payload[0];
                // 状态反馈不需要设置事件标志
            }
            break;
            
        /* ========== int32_t 类型数据 ========== */
        case MOTOR_POSITION_TARGET:
            if (command_type == CMD_TYPE_U32) {
                data_value = (data_payload[3] << 24) | (data_payload[2] << 16) | 
                            (data_payload[1] << 8) | data_payload[0];  /* 小端序 */
                CAN2_Set_Protocol_Change_Flag(address, data_value);
            }
            break;
            
        case MOTOR_POSITION_ACTUAL:
            if (command_type == CMD_TYPE_U32) {
                Protocol_Data.Motor_Position_Actual = (int32_t)((data_payload[3] << 24) | 
                                                                (data_payload[2] << 16) | 
                                                                (data_payload[1] << 8) | 
                                                                data_payload[0]);  /* 小端序 */
                // 实际值反馈不需要设置事件标志
            }
            break;
            
        /* ========== int16_t 类型数据 ========== */
        case MOTOR_VELOCITY_TARGET:
            if (command_type == CMD_TYPE_U16) {
                data_value = (data_payload[1] << 8) | data_payload[0];  /* 小端序 */
                CAN2_Set_Protocol_Change_Flag(address, data_value);
            }
            break;
            
        case MOTOR_VELOCITY_ACTUAL:
            if (command_type == CMD_TYPE_U16) {
                Protocol_Data.Motor_Velocity_Actual = (int16_t)((data_payload[1] << 8) | 
                                                                data_payload[0]);  /* 小端序 */
                // 实际值反馈不需要设置事件标志
            }
            break;
            
        /* ========== 系统状态 ========== */
        case SYSTEM_STATUS:
            if (command_type == CMD_TYPE_U8) {
                Protocol_Data.System_Status = data_payload[0];
                // 系统状态不需要设置事件标志
            }
            break;
            
        case SYSTEM_ERROR:
            if (command_type == CMD_TYPE_U16) {
                Protocol_Data.System_Error = (data_payload[1] << 8) | data_payload[0];  /* 小端序 */
                // 错误状态不需要设置事件标志
            }
            break;
            
        default:
            /* 未知地址 */
            System_Statistics.Invalid_Address_Count++;
            break;
    }
}

/**
 * @brief 事件标志设置接口函数
 * @param address: 协议地址
 * @param new_value: 新的数值
 * @retval None
 * @note 由CAN1模块实现，CAN2调用设置事件标志
 */
void CAN2_Set_Protocol_Change_Flag(uint16_t address, uint32_t new_value)
{
    // 调用CAN1模块提供的事件标志设置函数
    extern void CAN1_Set_Change_Flag(uint16_t address, uint32_t new_value);
    CAN1_Set_Change_Flag(address, new_value);
}
