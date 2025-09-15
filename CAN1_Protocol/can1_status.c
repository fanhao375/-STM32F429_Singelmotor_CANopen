#include "can1_protocol.h"
#include "can2_protocol.h"

// =============================================================================
// 状态反馈处理函数
// =============================================================================

/**
 * @brief 处理驱动器TPDO1状态反馈
 * @param node_id 节点ID
 * @param rx_data 接收到的数据
 */
void CAN1_Process_Status_Feedback(uint8_t node_id, uint8_t* rx_data)
{
    uint16_t statusword;
    int32_t position_actual;
    int16_t velocity_actual;
    
    // 解析状态数据（小端序）
    statusword = (rx_data[1] << 8) | rx_data[0];
    position_actual = (rx_data[5] << 24) | (rx_data[4] << 16) | 
                      (rx_data[3] << 8) | rx_data[2];
    velocity_actual = (rx_data[7] << 8) | rx_data[6];
    
    // 更新协议数据结构
    Protocol_Data.Motor_State = Convert_CIA402_State(statusword);
    Protocol_Data.Motor_Position_Actual = pulses_to_mm100(position_actual);
    Protocol_Data.Motor_Velocity_Actual = rpm_to_mmmin(velocity_actual);
    
    // 更新系统状态
    if (statusword & 0x0004) {  // Operation enabled (bit 2)
        Protocol_Data.System_Status = SYS_RUNNING;
    } else if (statusword & 0x0002) {  // Switched on (bit 1)
        Protocol_Data.System_Status = SYS_READY;
    } else {
        Protocol_Data.System_Status = SYS_STOPPED;
    }
    
    // 检查错误状态
    if (statusword & 0x0008) {  // Fault bit (bit 3)
        Protocol_Data.System_Error |= ERROR_MOTOR_FAULT;
        Protocol_Data.System_Status = SYS_ERROR;
    } else {
        // 清除电机故障标志
        Protocol_Data.System_Error &= ~ERROR_MOTOR_FAULT;
    }
}

/**
 * @brief CiA 402状态字转换为简化状态
 * @param statusword CiA 402状态字
 * @return 简化的电机状态
 */
uint8_t Convert_CIA402_State(uint16_t statusword)
{
    // CiA 402状态机状态提取 - 修正位掩码
    uint8_t state_bits = statusword & 0x006F;  // 提取状态相关位
    
    switch (state_bits) {
        case 0x0000:  // Not ready to switch on
            return STATE_NOT_READY;
            
        case 0x0040:  // Switch on disabled  
            return STATE_DISABLED;
            
        case 0x0021:  // Ready to switch on
            return STATE_READY;
            
        case 0x0023:  // Switched on
            return STATE_READY;
            
        case 0x0027:  // Operation enabled (bit 0,1,2,5 = 0x0027)
        case 0x0047:  // Operation enabled (bit 0,1,2,6 = 0x0047) - 添加这个匹配
            return STATE_RUNNING;
            
        case 0x0007:  // Quick stop active
            return STATE_STOPPING;
            
        case 0x000F:  // Fault reaction active
        case 0x0008:  // Fault
            return STATE_ERROR;
            
        default:
            return STATE_UNKNOWN;
    }
}

/**
 * @brief 处理SDO响应
 * @param node_id 节点ID
 * @param rx_data 接收到的数据
 */
void CAN1_Process_SDO_Response(uint8_t node_id, uint8_t* rx_data)
{
    uint8_t cmd = rx_data[0];
    uint16_t index = (rx_data[2] << 8) | rx_data[1];
    uint8_t subindex = rx_data[3];
    
    // 消除未使用变量警告
    (void)index;
    (void)subindex;
    
    if (cmd == SDO_RESP_SUCCESS) {  // 写入成功确认
        CAN1_Statistics.sdo_write_success++;
    }
    else if ((cmd & 0x80) == 0x80) {  // 错误响应
        uint32_t abort_code = (rx_data[7] << 24) | (rx_data[6] << 16) | 
                              (rx_data[5] << 8) | rx_data[4];
        
        // 消除未使用变量警告
        (void)abort_code;
        
        CAN1_Statistics.sdo_write_error++;
        Protocol_Data.System_Error |= ERROR_COMMUNICATION;
        
        // 记录具体的SDO错误（可选）
        // printf("SDO Error: Index 0x%04X:%02X, Code 0x%08X\n", index, subindex, abort_code);
    }
}

/**
 * @brief 处理紧急报文
 * @param node_id 节点ID  
 * @param rx_data 接收到的数据
 */
void CAN1_Process_Emergency(uint8_t node_id, uint8_t* rx_data)
{
    uint16_t error_code = (rx_data[1] << 8) | rx_data[0];
    uint8_t error_register = rx_data[2];
    // uint8_t error_data[5] = {rx_data[3], rx_data[4], rx_data[5], rx_data[6], rx_data[7]};
    
    // 消除未使用变量警告
    (void)error_code;
    (void)error_register;
    
    // 简化的错误处理
    Protocol_Data.System_Error |= ERROR_MOTOR_FAULT;
    Protocol_Data.System_Status = SYS_ERROR;
    Protocol_Data.Motor_State = STATE_ERROR;
    
    // 记录紧急错误
    CAN1_Statistics.emergency_received++;
    
    // 对于严重错误，立即停止电机
    if (error_code == 0x2310 ||  // 电流过大
        error_code == 0x8611) {  // 跟踪误差过大
        CAN1_Motor_Emergency_Stop(node_id);
    }
}

/**
 * @brief 处理心跳消息（简化版）
 * @param node_id 节点ID
 * @param rx_data 接收到的数据  
 */
void CAN1_Process_Heartbeat_Simple(uint8_t node_id, uint8_t* rx_data)
{
    uint8_t node_state = rx_data[0];
    
    // 更新心跳时间和在线状态
    CAN1_Statistics.Last_Heartbeat_Time = HAL_GetTick();
    CAN1_Statistics.Motor_Online = 1;
    
    // 简化版本：仅更新基本状态
    switch (node_state) {
        case 0x00:  // 引导状态
            Protocol_Data.System_Status = SYS_INITIALIZING;
            break;
            
        case 0x04:  // 停止状态
            Protocol_Data.System_Status = SYS_STOPPED;
            break;
            
        case 0x05:  // 操作状态
            if (Protocol_Data.System_Status != SYS_ERROR) {
                Protocol_Data.System_Status = SYS_RUNNING;
            }
            break;
            
        case 0x7F:  // 预操作状态
            Protocol_Data.System_Status = SYS_READY;
            break;
            
        default:
            // 未知状态，不改变当前状态
            break;
    }
}
