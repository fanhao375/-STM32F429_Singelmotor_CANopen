#include "can1_protocol.h"
#include "can2_protocol.h"  // 引入Protocol_Data定义

// =============================================================================
// 全局变量定义
// =============================================================================

// 事件标志实例（全局唯一，仅1字节）
volatile Protocol_Change_Flags_t Change_Flags = {0};

// CAN1消息缓冲区
CAN1_Message_t CAN1_RX_Buffer[CAN1_BUFFER_SIZE];
volatile uint8_t CAN1_RX_Write_Index = 0;
volatile uint8_t CAN1_RX_Read_Index = 0;
volatile uint8_t CAN1_RX_Count = 0;

// CAN1统计信息
CAN1_Statistics_t CAN1_Statistics = {0};

// =============================================================================
// CAN1初始化函数
// =============================================================================

/**
 * @brief CAN1简化初始化
 */
void CAN1_Simple_Init(void)
{
    // 1. 配置简化的过滤器（接收所有驱动器相关消息）
    CAN_FilterTypeDef sFilterConfig;
    sFilterConfig.FilterBank = 0;
    sFilterConfig.FilterMode = CAN_FILTERMODE_IDMASK;
    sFilterConfig.FilterScale = CAN_FILTERSCALE_32BIT;
    sFilterConfig.FilterIdHigh = 0x0000;
    sFilterConfig.FilterIdLow = 0x0000;
    sFilterConfig.FilterMaskIdHigh = 0x0000;  // 接收所有ID
    sFilterConfig.FilterMaskIdLow = 0x0000;
    sFilterConfig.FilterFIFOAssignment = CAN_RX_FIFO0;
    sFilterConfig.FilterActivation = ENABLE;
    sFilterConfig.SlaveStartFilterBank = 14;
    
    HAL_CAN_ConfigFilter(&hcan1, &sFilterConfig);
    
    // 2. 启动CAN1和中断
    HAL_CAN_Start(&hcan1);
    HAL_CAN_ActivateNotification(&hcan1, CAN_IT_RX_FIFO0_MSG_PENDING);
    
    // 3. 初始化统计数据和缓冲区
    CAN1_Init_Statistics();
    CAN1_RX_Write_Index = 0;
    CAN1_RX_Read_Index = 0;
    CAN1_RX_Count = 0;
    
    // 4. 初始化事件标志
    Change_Flags.byte = 0;
}

/**
 * @brief 初始化CAN1统计信息
 */
void CAN1_Init_Statistics(void)
{
    memset(&CAN1_Statistics, 0, sizeof(CAN1_Statistics));
    CAN1_Statistics.Last_Heartbeat_Time = HAL_GetTick();
}

// =============================================================================
// CAN1中断处理（仅缓存，不处理）
// =============================================================================

/**
 * @brief CAN1接收中断回调函数（仅缓存消息）
 * @note 此函数在stm32f4xx_it.c中被HAL_CAN_IRQHandler调用
 */
/**
 * @brief CAN1接收处理函数（由统一回调函数调用）
 * @param hcan: CAN句柄
 * @retval None
 */
void CAN1_RxFifo0_Handler(CAN_HandleTypeDef *hcan)
{
    CAN_RxHeaderTypeDef RxHeader;
    uint8_t RxData[8];
    
    if (HAL_CAN_GetRxMessage(&hcan1, CAN_RX_FIFO0, &RxHeader, RxData) == HAL_OK) {
        // 仅在缓冲区未满时缓存
        if (CAN1_RX_Count < CAN1_BUFFER_SIZE) {
            // ID过滤：仅接收驱动器相关消息
            uint16_t function_code = RxHeader.StdId & 0xF80;
            if (function_code == COB_ID_TPDO1_BASE ||  // TPDO1（状态反馈）
                function_code == COB_ID_SDO_RX_BASE || // SDO响应
                function_code == COB_ID_EMERGENCY_BASE || // 紧急报文
                function_code == COB_ID_HEARTBEAT_BASE) { // 心跳
                
                // 缓存消息
                CAN1_RX_Buffer[CAN1_RX_Write_Index].id = RxHeader.StdId;
                CAN1_RX_Buffer[CAN1_RX_Write_Index].dlc = RxHeader.DLC;
                memcpy(CAN1_RX_Buffer[CAN1_RX_Write_Index].data, RxData, 8);
                
                // 更新缓冲区索引
                CAN1_RX_Write_Index = (CAN1_RX_Write_Index + 1) % CAN1_BUFFER_SIZE;
                CAN1_RX_Count++;
                
                // 统计信息
                CAN1_Statistics.messages_received++;
            }
        } else {
            // 缓冲区满，记录丢失
            CAN1_Statistics.buffer_overrun++;
        }
    }
}

// =============================================================================
// 主循环处理函数
// =============================================================================

/**
 * @brief 处理CAN1缓冲区中的接收消息
 * @note 在主循环中调用，解析所有缓存的消息
 */
void CAN1_Process_Received_Messages(void)
{
    CAN1_Message_t message;
    
    // 处理缓冲区中的所有消息
    while (CAN1_RX_Count > 0) {
        // 获取消息
        message = CAN1_RX_Buffer[CAN1_RX_Read_Index];
        CAN1_RX_Read_Index = (CAN1_RX_Read_Index + 1) % CAN1_BUFFER_SIZE;
        CAN1_RX_Count--;
        
        // 解析消息
        uint8_t node_id = message.id & 0x7F;
        uint16_t function_code = message.id & 0xF80;
        
        switch(function_code) {
            case COB_ID_TPDO1_BASE:  // TPDO1 - 驱动器状态反馈
                CAN1_Process_Status_Feedback(node_id, message.data);
                CAN1_Statistics.pdo_received++;
                break;
                
            case COB_ID_SDO_RX_BASE:  // SDO响应
                CAN1_Process_SDO_Response(node_id, message.data);
                CAN1_Statistics.sdo_received++;
                break;
                
            case COB_ID_EMERGENCY_BASE:  // 紧急报文
                CAN1_Process_Emergency(node_id, message.data);
                CAN1_Statistics.emergency_received++;
                break;
                
            case COB_ID_HEARTBEAT_BASE:  // 心跳
                CAN1_Process_Heartbeat_Simple(node_id, message.data);
                CAN1_Statistics.heartbeat_received++;
                break;
                
            default:
                CAN1_Statistics.unknown_messages++;
                break;
        }
        
        CAN1_Statistics.messages_processed++;
    }
}

// =============================================================================
// 事件标志核心函数
// =============================================================================

/**
 * @brief CAN2解析完成后调用，设置对应的事件标志
 * @param address 协议地址
 * @param value 新值
 */
void CAN1_Set_Change_Flag(uint16_t address, uint32_t value)
{
    switch(address) {
        case MOTOR_COMMAND:
            Protocol_Data.Motor_Command = (uint8_t)value;
            Change_Flags.bits.command_changed = 1;     // 设置命令变化标志
            break;
            
        case MOTOR_MODE:
            Protocol_Data.Motor_Mode = (uint8_t)value;
            Change_Flags.bits.mode_changed = 1;        // 设置模式变化标志
            break;
            
        case MOTOR_POSITION_TARGET:
            Protocol_Data.Motor_Position_Target = (int32_t)value;
            Change_Flags.bits.position_changed = 1;    // 设置位置变化标志
            break;
            
        case MOTOR_VELOCITY_TARGET:
            Protocol_Data.Motor_Velocity_Target = (int16_t)value;
            Change_Flags.bits.velocity_changed = 1;    // 设置速度变化标志
            break;
            
        default:
            // 其他地址不设置标志，直接更新Protocol_Data即可
            break;
    }
}

/**
 * @brief CAN1核心监控函数：检查事件标志并处理Protocol_Data变化
 * @note 这是整个系统的核心函数，实现从上位机命令到驱动器控制的桥接
 */
void CAN1_Monitor_Protocol_Changes(void)
{
    uint8_t node_id = CAN1_NODE_ID;  // 默认驱动器节点ID
    
    // 检查命令变化标志
    if (Change_Flags.bits.command_changed) 
		{
        switch (Protocol_Data.Motor_Command) 
				{
            case CMD_ENABLE:
                // 仅使能电机，不启动运动
                CAN1_Motor_Enable(node_id);
                break;
                
            case CMD_START:
                // 启动运动（需要先设置好参数）
                CAN1_Start_Motion(node_id);
                break;
                
            case CMD_STOP:
                CAN1_Motor_Disable(node_id);
                break;
                
            case CMD_PAUSE:
                // 暂停运动（停止但保持使能）
                CAN1_Stop_Motion(node_id);
                break;
                
            case CMD_RESUME:
                // 恢复运动
                CAN1_Start_Motion(node_id);
                break;
                
            case CMD_EMERGENCY_STOP:
                CAN1_Motor_Emergency_Stop(node_id);
                break;
                
            case CMD_HOME:
                // 切换到回零模式并启动回零运动
                CAN1_Send_SDO_Write_1Byte(node_id, 0x6060, 0, MODE_HOMING);  // 设置回零模式
                HAL_Delay(10);
                // 启动回零运动
                CAN1_Start_Motion(node_id);
                break;
                
            case CMD_RESET:
                // 复位错误并重新使能
                CAN1_Motor_Disable(node_id);
                HAL_Delay(100);
                CAN1_Motor_Enable(node_id);
                break;
                
            default:
                break;
        }
        
        // 清除标志，防止重复执行
        Change_Flags.bits.command_changed = 0;
        CAN1_Statistics.command_changes++;
    }
    
    // 检查模式变化标志
    if (Change_Flags.bits.mode_changed) {
        switch (Protocol_Data.Motor_Mode) {
            case MODE_POSITION:
                CAN1_Send_SDO_Write_1Byte(node_id, 0x6060, 0, MODE_PROFILE_POSITION);  // 使用1字节格式
                break;
                
            case MODE_VELOCITY:
                CAN1_Send_SDO_Write_1Byte(node_id, 0x6060, 0, MODE_PROFILE_VELOCITY);  // 使用1字节格式
                break;
                
            case MODE_JOG:
                // 点动模式使用速度模式实现
                CAN1_Send_SDO_Write_1Byte(node_id, 0x6060, 0, MODE_PROFILE_VELOCITY);  // 使用1字节格式
                break;
                
            case MODE_HOME:
                CAN1_Send_SDO_Write_1Byte(node_id, 0x6060, 0, MODE_HOMING);  // 使用1字节格式
                break;
                
            default:
                break;
        }
        
        // 清除标志
        Change_Flags.bits.mode_changed = 0;
        CAN1_Statistics.mode_changes++;
    }
    
    // 检查位置目标变化标志（仅在位置模式下）
    if (Change_Flags.bits.position_changed && Protocol_Data.Motor_Mode == MODE_POSITION) {
        // 仅设置位置参数，不自动启动运动
        CAN1_Move_To_Position(node_id, Protocol_Data.Motor_Position_Target, 
                              Protocol_Data.Motor_Velocity_Target);
        
        // 清除标志
        Change_Flags.bits.position_changed = 0;
        CAN1_Statistics.position_commands++;
    }
    
    // 检查速度目标变化标志（在速度模式或点动模式下）
    if (Change_Flags.bits.velocity_changed && 
        (Protocol_Data.Motor_Mode == MODE_VELOCITY || Protocol_Data.Motor_Mode == MODE_JOG)) {
        // 仅设置速度参数，不自动启动运动
        CAN1_Send_Velocity_Command(node_id, Protocol_Data.Motor_Velocity_Target);
        
        // 清除标志
        Change_Flags.bits.velocity_changed = 0;
        CAN1_Statistics.velocity_commands++;
    }
    
    // 定期检查通信超时（每500ms检查一次）
    // 临时屏蔽心跳检测功能，便于测试
    /*
    static uint32_t last_check_time = 0;
    uint32_t current_time = HAL_GetTick();
    if (current_time - last_check_time > 500) {
        CAN1_Check_Communication_Timeout();
        last_check_time = current_time;
    }
    */
}

// =============================================================================
// 单位转换函数
// =============================================================================

/**
 * @brief 位置单位转换：mm*100 → 编码器脉冲
 */
int32_t mm100_to_pulses(int32_t position_mm100)
{
    return (position_mm100 * PULSES_PER_MM) / 100;
}

/**
 * @brief 位置单位转换：编码器脉冲 → mm*100
 */
int32_t pulses_to_mm100(int32_t position_pulses)
{
    return (position_pulses * 100) / PULSES_PER_MM;
}

/**
 * @brief 速度单位转换：mm/min → rpm
 */
int32_t mmmin_to_rpm(int16_t velocity_mmmin)
{
    return (velocity_mmmin * 1000) / LEADSCREW_PITCH;
}

/**
 * @brief 速度单位转换：rpm → mm/min
 */
int16_t rpm_to_mmmin(int32_t velocity_rpm)
{
    return (velocity_rpm * LEADSCREW_PITCH) / 1000;
}

// =============================================================================
// 辅助函数
// =============================================================================

/**
 * @brief 检查通信超时
 */
void CAN1_Check_Communication_Timeout(void)
{
    uint32_t current_time = HAL_GetTick();
    
    if (current_time - CAN1_Statistics.Last_Heartbeat_Time > 5000) {  // 5秒超时
        CAN1_Statistics.Motor_Online = 0;
        Protocol_Data.System_Error |= ERROR_COMMUNICATION;
        Protocol_Data.System_Status = SYS_ERROR;
    }
}

// =============================================================================
// CAN发送队列管理
// =============================================================================

/**
 * @brief 将消息添加到CAN1发送队列
 * @param msg 要发送的消息
 * @return HAL状态
 * @note 简化版本，直接发送，不使用队列
 */
HAL_StatusTypeDef CAN1_Add_To_Send_Queue(CAN1_Message_t* msg)
{
    CAN_TxHeaderTypeDef TxHeader;
    uint32_t TxMailbox;
    HAL_StatusTypeDef result;  // 添加变量声明
    
    // 设置发送头
    TxHeader.StdId = msg->id;
    TxHeader.ExtId = 0x00;
    TxHeader.RTR = CAN_RTR_DATA;
    TxHeader.IDE = CAN_ID_STD;
    TxHeader.DLC = msg->dlc;
    TxHeader.TransmitGlobalTime = DISABLE;
    
    // 发送消息
    result = HAL_CAN_AddTxMessage(&hcan1, &TxHeader, msg->data, &TxMailbox);
    
    
    return result;  // 在这行设置断点，查看result的值
}

// =============================================================================
// CAN1控制命令函数
// =============================================================================

/**
 * @brief 发送基本控制命令给驱动器
 * @param node_id 节点ID
 * @param controlword 控制字
 * @param target_position 目标位置
 */
void CAN1_Send_Control_Command(uint8_t node_id, uint16_t controlword, int32_t target_position)
{
    CAN1_Message_t can_msg;
    can_msg.id = COB_ID_RPDO1_BASE + node_id;  // RPDO1 ID
    can_msg.dlc = 8;
    
    // 控制字 (Byte 0-1)
    can_msg.data[0] = controlword & 0xFF;
    can_msg.data[1] = (controlword >> 8) & 0xFF;
    
    // 目标位置 (Byte 2-5)
    can_msg.data[2] = target_position & 0xFF;
    can_msg.data[3] = (target_position >> 8) & 0xFF;
    can_msg.data[4] = (target_position >> 16) & 0xFF;
    can_msg.data[5] = (target_position >> 24) & 0xFF;
    
    // 保留字节
    can_msg.data[6] = 0x00;
    can_msg.data[7] = 0x00;
    
    CAN1_Add_To_Send_Queue(&can_msg);
}

/**
 * @brief 电机使能 - 实现完整的CiA402状态机序列
 * @param node_id 节点ID
 */
void CAN1_Motor_Enable(uint8_t node_id)
{
    // 步骤0: 确保NMT处于Operational状态
    CAN1_Send_NMT_Start(node_id);
    HAL_Delay(100);  // 等待NMT状态切换
    
    // 步骤1: Shutdown (状态机复位)
    CAN1_Send_SDO_Write_2Byte(node_id, 0x6040, 0, CTRL_SHUTDOWN);  // 0x06
    HAL_Delay(50);
    
    // 步骤2: Switch On
    CAN1_Send_SDO_Write_2Byte(node_id, 0x6040, 0, CTRL_SWITCH_ON);  // 0x07
    HAL_Delay(50);
    
    // 步骤3: Enable Operation
    CAN1_Send_SDO_Write_2Byte(node_id, 0x6040, 0, CTRL_ENABLE_OPERATION);  // 0x0F
}

/**
 * @brief 电机禁用 - 使用正确的SDO格式
 */
void CAN1_Motor_Disable(uint8_t node_id)
{
    CAN1_Send_SDO_Write_2Byte(node_id, 0x6040, 0, CTRL_SHUTDOWN);  // 0x06
}

/**
 * @brief 电机紧急停止 - 使用正确的SDO格式
 */
void CAN1_Motor_Emergency_Stop(uint8_t node_id)
{
    CAN1_Send_SDO_Write_2Byte(node_id, 0x6040, 0, CTRL_QUICK_STOP);  // 0x02
}

// =============================================================================
// NMT状态管理函数
// =============================================================================

/**
 * @brief 发送NMT启动命令，切换节点到Operational状态
 * @param node_id 节点ID
 */
void CAN1_Send_NMT_Start(uint8_t node_id)
{
    CAN1_Message_t can_msg;
    can_msg.id = COB_ID_NMT;  // NMT命令ID (固定0x000)
    can_msg.dlc = 2;
    can_msg.data[0] = NMT_START_REMOTE_NODE;  // 0x01
    can_msg.data[1] = node_id;
    can_msg.data[2] = 0x00;  // 填充
    can_msg.data[3] = 0x00;
    can_msg.data[4] = 0x00;
    can_msg.data[5] = 0x00;
    can_msg.data[6] = 0x00;
    can_msg.data[7] = 0x00;
    
    CAN1_Add_To_Send_Queue(&can_msg);
}

/**
 * @brief 发送NMT停止命令
 * @param node_id 节点ID
 */
void CAN1_Send_NMT_Stop(uint8_t node_id)
{
    CAN1_Message_t can_msg;
    can_msg.id = COB_ID_NMT;
    can_msg.dlc = 2;
    can_msg.data[0] = NMT_STOP_REMOTE_NODE;  // 0x02
    can_msg.data[1] = node_id;
    memset(&can_msg.data[2], 0, 6);
    
    CAN1_Add_To_Send_Queue(&can_msg);
}

/**
 * @brief 发送NMT重置命令
 * @param node_id 节点ID
 */
void CAN1_Send_NMT_Reset(uint8_t node_id)
{
    CAN1_Message_t can_msg;
    can_msg.id = COB_ID_NMT;
    can_msg.dlc = 2;
    can_msg.data[0] = NMT_RESET_NODE;  // 0x81
    can_msg.data[1] = node_id;
    memset(&can_msg.data[2], 0, 6);
    
    CAN1_Add_To_Send_Queue(&can_msg);
}

// =============================================================================
// SDO通信函数 (根据数据长度分别实现)
// =============================================================================

/**
 * @brief SDO写入1字节数据 (用于操作模式6060h等)
 */
void CAN1_Send_SDO_Write_1Byte(uint8_t node_id, uint16_t index, uint8_t subindex, uint8_t data)
{
    CAN1_Message_t can_msg;
    can_msg.id = COB_ID_SDO_TX_BASE + node_id;
    can_msg.dlc = 8;
    
    can_msg.data[0] = SDO_CMD_WRITE_1BYTE;  // 0x2F
    can_msg.data[1] = index & 0xFF;
    can_msg.data[2] = (index >> 8) & 0xFF;
    can_msg.data[3] = subindex;
    can_msg.data[4] = data;
    can_msg.data[5] = 0x00;
    can_msg.data[6] = 0x00;
    can_msg.data[7] = 0x00;
    
    CAN1_Add_To_Send_Queue(&can_msg);
}

/**
 * @brief SDO写入2字节数据 (用于控制字6040h等)
 */
void CAN1_Send_SDO_Write_2Byte(uint8_t node_id, uint16_t index, uint8_t subindex, uint16_t data)
{
    CAN1_Message_t can_msg;
    can_msg.id = COB_ID_SDO_TX_BASE + node_id;
    can_msg.dlc = 8;
    
    can_msg.data[0] = SDO_CMD_WRITE_2BYTE;  // 0x2B
    can_msg.data[1] = index & 0xFF;
    can_msg.data[2] = (index >> 8) & 0xFF;
    can_msg.data[3] = subindex;
    can_msg.data[4] = data & 0xFF;
    can_msg.data[5] = (data >> 8) & 0xFF;
    can_msg.data[6] = 0x00;
    can_msg.data[7] = 0x00;
    
    CAN1_Add_To_Send_Queue(&can_msg);
}

/**
 * @brief SDO写入4字节数据 (用于位置、速度、加速度等)
 */
void CAN1_Send_SDO_Write_4Byte(uint8_t node_id, uint16_t index, uint8_t subindex, uint32_t data)
{
    CAN1_Message_t can_msg;
    can_msg.id = COB_ID_SDO_TX_BASE + node_id;
    can_msg.dlc = 8;
    
    can_msg.data[0] = SDO_CMD_WRITE_4BYTE;  // 0x23
    can_msg.data[1] = index & 0xFF;
    can_msg.data[2] = (index >> 8) & 0xFF;
    can_msg.data[3] = subindex;
    can_msg.data[4] = data & 0xFF;
    can_msg.data[5] = (data >> 8) & 0xFF;
    can_msg.data[6] = (data >> 16) & 0xFF;
    can_msg.data[7] = (data >> 24) & 0xFF;
    
    CAN1_Add_To_Send_Queue(&can_msg);
}

/**
 * @brief 简化的SDO写入函数（保持向后兼容）
 */
void CAN1_Send_SDO_Write_Simple(uint8_t node_id, uint16_t index, uint8_t subindex, uint32_t data)
{
    // 默认使用4字节格式 (向后兼容)
    CAN1_Send_SDO_Write_4Byte(node_id, index, subindex, data);
}

// =============================================================================
// 运动控制函数
// =============================================================================

/**
 * @brief 设置位置参数（仅设置参数，不启动）
 * @param node_id 节点ID
 * @param target_position_mm100 目标位置（mm*100）
 * @param velocity_mmmin 运动速度（mm/min）
 */
void CAN1_Move_To_Position(uint8_t node_id, int32_t target_position_mm100, uint16_t velocity_mmmin)
{
    // 单位转换
    int32_t target_pulses = mm100_to_pulses(target_position_mm100);
    int32_t velocity_rpm = mmmin_to_rpm(velocity_mmmin);
    
    // 仅设置轮廓速度参数 (4字节数据)
    CAN1_Send_SDO_Write_4Byte(node_id, 0x6081, 0, velocity_rpm);
    
    // 仅设置目标位置参数 (4字节数据)
    CAN1_Send_SDO_Write_4Byte(node_id, 0x607A, 0, target_pulses);
}

/**
 * @brief 设置目标速度（仅设置参数，不启动）
 * @param node_id 节点ID
 * @param target_velocity 目标速度（rpm）
 */
void CAN1_Send_Velocity_Command(uint8_t node_id, int32_t target_velocity)
{
    // 仅设置目标速度参数 (4字节数据)
    CAN1_Send_SDO_Write_4Byte(node_id, 0x60FF, 0, target_velocity);
}

/**
 * @brief 启动运动（适用于位置模式和速度模式）
 * @param node_id 节点ID
 */
void CAN1_Start_Motion(uint8_t node_id)
{
    // 发送启动运动命令 (控制字0x1F = 新设定点)
    CAN1_Send_SDO_Write_2Byte(node_id, 0x6040, 0, CTRL_NEW_SET_POINT);  // 0x1F
}

/**
 * @brief 停止运动（保持使能状态）
 * @param node_id 节点ID
 */
void CAN1_Stop_Motion(uint8_t node_id)
{
    // 发送停止运动命令 (控制字0x0F = 使能但不运动)
    CAN1_Send_SDO_Write_2Byte(node_id, 0x6040, 0, CTRL_ENABLE_OPERATION);  // 0x0F
}

/**
 * @brief CAN1主循环任务（外部调用接口）
 */
void CAN1_Main_Loop_Task(void)
{
    // 1. 处理接收到的CAN1消息（驱动器反馈）
    CAN1_Process_Received_Messages();
    
    // 2. 检查事件标志并处理Protocol_Data变化（核心功能）
    CAN1_Monitor_Protocol_Changes();
}
