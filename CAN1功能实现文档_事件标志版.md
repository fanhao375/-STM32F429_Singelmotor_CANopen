# STM32F429ZET6 CAN1功能实现文档 - 事件标志架构版

## 文档版本信息
- **版本**: V2.0 事件标志架构版
- **日期**: 2024年
- **适用**: STM32F429ZET6裸机系统
- **架构**: 事件标志驱动的简化CANopen控制

---

## 1. 系统架构概述

### 1.1 整体架构
```
上位机 ←[CAN2:PB5/PB6]→ STM32F429ZET6 ←[CAN1:PB8/PB9]→ 驱动器(CANopen)
              ↓                    ↓                      ↓
        简化协议               事件标志桥接            标准CANopen
```

### 1.2 事件标志驱动核心设计
```
CAN2接收消息 → 解析并更新Protocol_Data → 设置Change_Flags → CAN1检测标志 → 发送驱动器命令 → 清除标志
```

### 1.3 关键优势
- **内存高效**: 仅用1字节标志位替代8字节静态变量
- **单次执行**: 每个命令只执行一次，避免重复
- **实时响应**: 标志设置后立即在下个主循环处理
- **裸机优化**: 适合无操作系统的单片机环境

---

## 2. 事件标志核心实现

### 2.1 事件标志定义
```c
// 事件标志联合体（裸机系统优化版）
typedef union {
    struct {
        uint8_t command_changed : 1;    // 命令变化标志
        uint8_t mode_changed : 1;       // 模式变化标志  
        uint8_t position_changed : 1;   // 位置目标变化标志
        uint8_t velocity_changed : 1;   // 速度目标变化标志
        uint8_t reserved : 4;           // 保留位，可扩展
    } bits;
    uint8_t byte;                       // 字节访问方式
} Protocol_Change_Flags_t;

// 全局事件标志（仅使用1字节内存）
volatile Protocol_Change_Flags_t Change_Flags = {0};
```

### 2.2 事件标志设置函数
```c
// CAN2解析完成后调用此函数设置对应标志
void CAN1_Set_Change_Flag(uint16_t address, uint32_t value)
{
    switch(address) {
        case MOTOR_COMMAND:
            Protocol_Data.Motor_Command = value;
            Change_Flags.bits.command_changed = 1;     // 设置命令变化标志
            break;
            
        case MOTOR_MODE:
            Protocol_Data.Motor_Mode = value;
            Change_Flags.bits.mode_changed = 1;        // 设置模式变化标志
            break;
            
        case MOTOR_POSITION_TARGET:
            Protocol_Data.Motor_Position_Target = value;
            Change_Flags.bits.position_changed = 1;    // 设置位置变化标志
            break;
            
        case MOTOR_VELOCITY_TARGET:
            Protocol_Data.Motor_Velocity_Target = value;
            Change_Flags.bits.velocity_changed = 1;    // 设置速度变化标志
            break;
    }
}
```

### 2.3 CAN1标志检测和处理函数
```c
// CAN1核心监控函数：检查事件标志并处理
void CAN1_Monitor_Protocol_Changes(void)
{
    uint8_t node_id = 1;  // 默认驱动器节点ID
    
    // 检查命令变化标志
    if (Change_Flags.bits.command_changed) {
        switch (Protocol_Data.Motor_Command) {
            case CMD_ENABLE:
                // 仅使能电机，不启动运动（完整CiA402状态机）
                CAN1_Motor_Enable(node_id);
                break;
            case CMD_START:
                // 启动运动（需要先设置好参数）
                CAN1_Start_Motion(node_id);
                break;
            case CMD_PAUSE:
                // 暂停运动（停止但保持使能）
                CAN1_Stop_Motion(node_id);
                break;
            case CMD_RESUME:
                // 恢复运动
                CAN1_Start_Motion(node_id);
                break;
            case CMD_STOP:
                CAN1_Motor_Disable(node_id);
                break;
            case CMD_EMERGENCY_STOP:
                CAN1_Motor_Emergency_Stop(node_id);
                break;
            case CMD_HOME:
                // 切换到回零模式并启动回零运动
                CAN1_Send_SDO_Write_1Byte(node_id, 0x6060, 0, MODE_HOMING);
                HAL_Delay(10);
                CAN1_Start_Motion(node_id);
                break;
            case CMD_RESET:
                // 复位错误并重新使能
                CAN1_Motor_Disable(node_id);
                HAL_Delay(100);
                CAN1_Motor_Enable(node_id);
                break;
        }
        Change_Flags.bits.command_changed = 0;         // 清除标志，防止重复执行
        CAN1_Statistics.command_changes++;
    }
    
    // 检查模式变化标志
    if (Change_Flags.bits.mode_changed) {
        switch (Protocol_Data.Motor_Mode) {
            case MODE_POSITION:
                CAN1_Send_SDO_Write_1Byte(node_id, 0x6060, 0, MODE_PROFILE_POSITION);
                break;
            case MODE_VELOCITY:
                CAN1_Send_SDO_Write_1Byte(node_id, 0x6060, 0, MODE_PROFILE_VELOCITY);
                break;
            case MODE_JOG:
                // 点动模式使用速度模式实现
                CAN1_Send_SDO_Write_1Byte(node_id, 0x6060, 0, MODE_PROFILE_VELOCITY);
                break;
            case MODE_HOME:
                CAN1_Send_SDO_Write_1Byte(node_id, 0x6060, 0, MODE_HOMING);
                break;
        }
        Change_Flags.bits.mode_changed = 0;            // 清除标志
        CAN1_Statistics.mode_changes++;
    }
    
    // 检查位置目标变化标志（仅在位置模式下）
    if (Change_Flags.bits.position_changed && Protocol_Data.Motor_Mode == MODE_POSITION) {
        // 仅设置位置参数，不自动启动运动
        CAN1_Move_To_Position(node_id, Protocol_Data.Motor_Position_Target, 
                              Protocol_Data.Motor_Velocity_Target);
        Change_Flags.bits.position_changed = 0;        // 清除标志
        CAN1_Statistics.position_commands++;
    }
    
    // 检查速度目标变化标志（在速度模式或点动模式下）
    if (Change_Flags.bits.velocity_changed && 
        (Protocol_Data.Motor_Mode == MODE_VELOCITY || Protocol_Data.Motor_Mode == MODE_JOG)) {
        // 仅设置速度参数，不自动启动运动
        CAN1_Send_Velocity_Command(node_id, Protocol_Data.Motor_Velocity_Target);
        Change_Flags.bits.velocity_changed = 0;        // 清除标志
        CAN1_Statistics.velocity_commands++;
    }
    
    // 定期检查通信超时（每500ms检查一次）
    static uint32_t last_check_time = 0;
    uint32_t current_time = HAL_GetTick();
    if (current_time - last_check_time > 500) {
        CAN1_Check_Communication_Timeout();
        last_check_time = current_time;
    }
}
```

---

## 3. CAN1硬件和通信配置

### 3.1 硬件配置
```c
// CAN1硬件参数
#define CAN1_BAUDRATE       500000      // 500Kbps
#define CAN1_RX_PIN         GPIO_PIN_8  // PB8
#define CAN1_TX_PIN         GPIO_PIN_9  // PB9
#define CAN1_GPIO_PORT      GPIOB
```

### 3.2 CAN1初始化
```c
void CAN1_Simple_Init(void)
{
    // 1. HAL CAN初始化
    MX_CAN1_Init();
    
    // 2. 配置简化的过滤器（接收所有驱动器相关消息）
    CAN_FilterTypeDef sFilterConfig;
    sFilterConfig.FilterBank = 0;
    sFilterConfig.FilterMode = CAN_FILTERMODE_IDMASK;
    sFilterConfig.FilterScale = CAN_FILTERSCALE_32BIT;
    sFilterConfig.FilterIdHigh = 0x0000;
    sFilterConfig.FilterIdLow = 0x0000;
    sFilterConfig.FilterMaskIdHigh = 0x0000;
    sFilterConfig.FilterMaskIdLow = 0x0000;
    sFilterConfig.FilterFIFOAssignment = CAN_RX_FIFO0;
    sFilterConfig.FilterActivation = ENABLE;
    sFilterConfig.SlaveStartFilterBank = 14;
    
    HAL_CAN_ConfigFilter(&hcan1, &sFilterConfig);
    
    // 3. 启动CAN1和中断
    HAL_CAN_Start(&hcan1);
    HAL_CAN_ActivateNotification(&hcan1, CAN_IT_RX_FIFO0_MSG_PENDING);
    
    // 4. 初始化统计数据和缓冲区
    memset(&CAN1_Statistics, 0, sizeof(CAN1_Statistics));
    CAN1_RX_Write_Index = 0;
    CAN1_RX_Read_Index = 0;
    CAN1_RX_Count = 0;
}
```

---

## 4. CAN1中断缓存和主循环处理

### 4.1 CAN1消息缓存结构
```c
// CAN1消息结构体
typedef struct {
    uint32_t id;
    uint8_t dlc;
    uint8_t data[8];
} CAN1_Message_t;

// CAN1环形缓冲区
#define CAN1_BUFFER_SIZE 32
CAN1_Message_t CAN1_RX_Buffer[CAN1_BUFFER_SIZE];
volatile uint8_t CAN1_RX_Write_Index = 0;
volatile uint8_t CAN1_RX_Read_Index = 0;
volatile uint8_t CAN1_RX_Count = 0;
```

### 4.2 CAN1中断处理（仅缓存）
```c
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    CAN_RxHeaderTypeDef RxHeader;
    uint8_t RxData[8];
    
    if (hcan == &hcan1) {
        if (HAL_CAN_GetRxMessage(&hcan1, CAN_RX_FIFO0, &RxHeader, RxData) == HAL_OK) {
            // 仅在缓冲区未满时缓存
            if (CAN1_RX_Count < CAN1_BUFFER_SIZE) {
                // ID过滤：仅接收驱动器相关消息
                uint16_t function_code = RxHeader.StdId & 0xF80;
                if (function_code == 0x180 ||  // TPDO1（状态反馈）
                    function_code == 0x580 ||  // SDO响应
                    function_code == 0x080 ||  // 紧急报文
                    function_code == 0x700) {  // 心跳
                    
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
}
```

### 4.3 主循环处理函数
```c
// 主循环中处理CAN1接收消息
void CAN1_Process_Received_Messages(void)
{
    CAN1_Message_t message;
    
    // 处理缓冲区中的所有消息
    while (CAN1_RX_Count > 0) {
        // 获取消息
        message = CAN1_RX_Buffer[CAN1_RX_Read_Index];
        CAN1_RX_Read_Index = (CAN1_RX_Read_Index + 1) % CAN1_BUFFER_SIZE;
        CAN1_RX_Count--;
        
        // 处理消息
        uint8_t node_id = message.id & 0x7F;
        uint16_t function_code = message.id & 0xF80;
        
        switch(function_code) {
            case 0x180:  // TPDO1 - 驱动器状态反馈
                CAN1_Process_Status_Feedback(node_id, message.data);
                CAN1_Statistics.pdo_received++;
                break;
                
            case 0x580:  // SDO响应
                CAN1_Process_SDO_Response(node_id, message.data);
                CAN1_Statistics.sdo_received++;
                break;
                
            case 0x080:  // 紧急报文
                CAN1_Process_Emergency(node_id, message.data);
                CAN1_Statistics.emergency_received++;
                break;
                
            case 0x700:  // 心跳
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
```

---

## 5. 驱动器控制命令发送

### 5.1 基本控制命令
```c
// 简化的控制指令发送
void CAN1_Send_Control_Command(uint8_t node_id, uint16_t controlword, int32_t target_position)
{
    CAN1_Message_t can_msg;
    can_msg.id = 0x200 + node_id;  // RPDO1 ID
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

// 电机使能控制
void CAN1_Motor_Enable(uint8_t node_id)
{
    CAN1_Send_Control_Command(node_id, CTRL_ENABLE_OPERATION, 0);
}

void CAN1_Motor_Disable(uint8_t node_id)
{
    CAN1_Send_Control_Command(node_id, CTRL_SHUTDOWN, 0);
}

void CAN1_Motor_Emergency_Stop(uint8_t node_id)
{
    CAN1_Send_Control_Command(node_id, CTRL_QUICK_STOP, 0);
}
```

### 5.2 简化SDO通信
```c
// 简化的SDO写入函数（仅支持常用操作）
void CAN1_Send_SDO_Write_Simple(uint8_t node_id, uint16_t index, uint8_t subindex, uint32_t data)
{
    CAN1_Message_t can_msg;
    can_msg.id = 0x600 + node_id;  // SDO TX ID
    can_msg.dlc = 8;
    
    // SDO写入命令（4字节数据）
    can_msg.data[0] = 0x23;  // 写4字节命令
    can_msg.data[1] = index & 0xFF;
    can_msg.data[2] = (index >> 8) & 0xFF;
    can_msg.data[3] = subindex;
    can_msg.data[4] = data & 0xFF;
    can_msg.data[5] = (data >> 8) & 0xFF;
    can_msg.data[6] = (data >> 16) & 0xFF;
    can_msg.data[7] = (data >> 24) & 0xFF;
    
    CAN1_Add_To_Send_Queue(&can_msg);
}

// 简化的SDO响应处理
void CAN1_Process_SDO_Response(uint8_t node_id, uint8_t* rx_data)
{
    uint8_t cmd = rx_data[0];
    
    if (cmd == 0x60) {  // 写入成功确认
        CAN1_Statistics.sdo_write_success++;
    }
    else if ((cmd & 0x80) == 0x80) {  // 错误响应
        CAN1_Statistics.sdo_write_error++;
        Protocol_Data.System_Error |= ERROR_COMMUNICATION;
    }
}
```

### 5.3 运动控制函数
```c
// 简化的位置控制
void CAN1_Move_To_Position(uint8_t node_id, int32_t target_position_mm100, uint16_t velocity_mmmin)
{
    // 单位转换
    int32_t target_pulses = mm100_to_pulses(target_position_mm100);
    int32_t velocity_rpm = mmmin_to_rpm(velocity_mmmin);
    
    // 设置轮廓速度
    CAN1_Send_SDO_Write_Simple(node_id, 0x6081, 0, velocity_rpm);
    
    // 设置目标位置并启动运动
    CAN1_Send_Control_Command(node_id, CTRL_NEW_SET_POINT, target_pulses);
}

// 速度控制命令发送
void CAN1_Send_Velocity_Command(uint8_t node_id, int32_t target_velocity)
{
    CAN1_Send_SDO_Write_Simple(node_id, 0x60FF, 0x00, target_velocity);
}
```

---

## 6. 驱动器状态反馈处理

### 6.1 状态反馈处理
```c
// 处理驱动器TPDO1状态反馈
void CAN1_Process_Status_Feedback(uint8_t node_id, uint8_t* rx_data)
{
    uint16_t statusword;
    int32_t position_actual;
    int16_t velocity_actual;
    
    // 解析状态数据
    statusword = (rx_data[1] << 8) | rx_data[0];
    position_actual = (rx_data[5] << 24) | (rx_data[4] << 16) | 
                      (rx_data[3] << 8) | rx_data[2];
    velocity_actual = (rx_data[7] << 8) | rx_data[6];
    
    // 更新协议数据结构
    Protocol_Data.Motor_State = Convert_CIA402_State(statusword);
    Protocol_Data.Motor_Position_Actual = pulses_to_mm100(position_actual);
    Protocol_Data.Motor_Velocity_Actual = rpm_to_mmmin(velocity_actual);
    Protocol_Data.System_Status = (statusword & 0x0008) ? SYS_RUNNING : SYS_READY;
}

// CiA 402状态转换
uint8_t Convert_CIA402_State(uint16_t statusword)
{
    if (statusword & 0x0008) return STATE_RUNNING;      // Operation enabled
    else if (statusword & 0x0004) return STATE_READY;   // Switched on
    else if (statusword & 0x0001) return STATE_READY;   // Ready to switch on
    else return STATE_STOPPED;                          // Not ready
}
```

### 6.2 单位转换
```c
// 位置单位转换：mm*100 ↔ 编码器脉冲
#define ENCODER_RESOLUTION      4000    // 编码器分辨率
#define LEADSCREW_PITCH         5       // 丝杠螺距(mm/圈)
#define PULSES_PER_MM           (ENCODER_RESOLUTION / LEADSCREW_PITCH)

int32_t mm100_to_pulses(int32_t position_mm100) {
    return (position_mm100 * PULSES_PER_MM) / 100;
}

int32_t pulses_to_mm100(int32_t position_pulses) {
    return (position_pulses * 100) / PULSES_PER_MM;
}

// 速度单位转换：mm/min ↔ rpm
int32_t mmmin_to_rpm(int16_t velocity_mmmin) {
    return (velocity_mmmin * 1000) / LEADSCREW_PITCH;
}

int16_t rpm_to_mmmin(int32_t velocity_rpm) {
    return (velocity_rpm * LEADSCREW_PITCH) / 1000;
}
```

---

## 7. 主循环集成

### 7.1 CAN1主循环任务
```c
// CAN1主循环任务（在main中调用）
void CAN1_Main_Loop_Task(void)
{
    // 1. 处理接收到的CAN1消息（驱动器反馈）
    CAN1_Process_Received_Messages();
    
    // 2. 检查事件标志并处理Protocol_Data变化（核心功能）
    CAN1_Monitor_Protocol_Changes();
}
```

### 7.2 完整main函数集成示例
```c
int main(void)
{
    // 系统初始化
    HAL_Init();
    SystemClock_Config();
    
    // CAN初始化
    CAN2_Protocol_Init();  // 上位机通信
    CAN1_Simple_Init();    // 驱动器通信
    
    // 初始化事件标志
    Change_Flags.byte = 0;
    
    // 其他初始化...
    
    while (1)
    {
        // CAN2任务：处理上位机消息（可能设置Change_Flags）
        CAN2_Process_Received_Messages();
        
        // CAN1任务：检查标志并处理驱动器通信
        CAN1_Main_Loop_Task();
        
        // 其他任务...
        HAL_Delay(1);  // 1ms任务周期
    }
}
```

### 7.3 CAN2集成示例
```c
// CAN2解析函数中集成事件标志
void CAN2_Process_Protocol_Message(uint16_t address, uint8_t cmd_type, uint32_t data)
{
    // CAN2解析完成后，调用标志设置函数
    CAN1_Set_Change_Flag(address, data);
    
    // 发送应答给上位机
    CAN2_Send_Response(address, cmd_type, data);
}
```

---

## 8. 完整控制流程仿真示例

### 8.1 电机使能流程（新协议版 - 分离式控制）
```
步骤1：上位机发送电机使能命令
上位机 → CAN2: ID=0x416, Data=[00 00 10 07 00 00 00 00]
说明：地址0x00(Motor_Command), 命令0x10(1字节), 数据0x07(CMD_ENABLE)

步骤2：CAN2应答确认
CAN2 → 上位机: ID=0x561, Data=[00 00 10 07 00 00 00 00] 
说明：原数据回传，确认接收成功

步骤3：MCU内部数据更新
Protocol_Data.Motor_Command = 7 (CMD_ENABLE)
Change_Flags.bits.command_changed = 1  // 设置事件标志

步骤4：CAN1执行完整CiA402使能序列
CAN1检测到Change_Flags.bits.command_changed = 1
4.1 发送NMT启动: CAN1 → 驱动器: ID=0x000, Data=[01 01 00 00 00 00 00 00]
4.2 发送Shutdown: CAN1 → 驱动器: ID=0x601, Data=[2B 40 60 00 06 00 00 00] 
4.3 发送Switch On: CAN1 → 驱动器: ID=0x601, Data=[2B 40 60 00 07 00 00 00]
4.4 发送Enable Operation: CAN1 → 驱动器: ID=0x601, Data=[2B 40 60 00 0F 00 00 00]
Change_Flags.bits.command_changed = 0  // 清除标志

步骤5：驱动器状态反馈
驱动器 → CAN1: ID=0x581, Data=[60 40 60 00 00 00 00 00] (SDO确认)
驱动器 → CAN1: ID=0x181, Data=[47 00 00 00 00 00 00 00] (TPDO1状态)
说明：状态字0x0047(Operation enabled, 已使能但未运动)

步骤6：MCU更新协议数据
Protocol_Data.Motor_State = STATE_READY
Protocol_Data.System_Status = SYS_READY
```

### 8.2 速度控制流程（参数设置与启动分离）
```
步骤1：上位机设置速度模式
上位机 → CAN2: ID=0x416, Data=[01 00 10 02 00 00 00 00]
说明：地址0x01(Motor_Mode), 命令0x10(1字节), 数据0x02(MODE_VELOCITY)

步骤2：MCU处理模式变化
Protocol_Data.Motor_Mode = 2 (MODE_VELOCITY)
Change_Flags.bits.mode_changed = 1
CAN1 → 驱动器: ID=0x601, Data=[2F 60 60 00 03 00 00 00]  // 设置速度模式
说明：SDO设置操作模式6060h=3(轮廓速度模式)

步骤3：上位机设置目标速度5000rpm
上位机 → CAN2: ID=0x416, Data=[0B 00 1F 88 13 00 00 00]
说明：地址0x0B(Motor_Velocity_Target), 命令0x1F(4字节), 数据0x00001388(5000rpm)

步骤4：MCU设置速度参数（仅设置，不启动）
Protocol_Data.Motor_Velocity_Target = 5000 (rpm)
Change_Flags.bits.velocity_changed = 1
CAN1 → 驱动器: ID=0x601, Data=[23 FF 60 00 88 13 00 00]  // 设置目标速度
说明：仅设置60FFh目标速度参数，不启动运动

步骤5：上位机发送启动命令
上位机 → CAN2: ID=0x416, Data=[00 00 10 01 00 00 00 00]
说明：地址0x00(Motor_Command), 命令0x10(1字节), 数据0x01(CMD_START)

步骤6：MCU启动运动
Protocol_Data.Motor_Command = 1 (CMD_START)
Change_Flags.bits.command_changed = 1
CAN1 → 驱动器: ID=0x601, Data=[2B 40 60 00 1F 00 00 00]  // 启动运动
说明：控制字6040h=0x1F(新设定点，启动运动)

步骤7：驱动器开始运动并反馈状态
驱动器 → CAN1: ID=0x181, Data=[47 00 00 00 00 00 88 13]
说明：状态字0x0047(运行中), 当前速度0x1388(5000rpm)
```

### 8.3 位置控制流程（新协议版）
```
步骤1：上位机设置位置模式
上位机 → CAN2: ID=0x416, Data=[01 00 10 01 00 00 00 00]
说明：设置MODE_POSITION

步骤2：上位机设置位置参数
上位机 → CAN2: ID=0x416, Data=[03 00 1F 10 27 00 00 00]  // 目标位置1000(10.00mm)
上位机 → CAN2: ID=0x416, Data=[0B 00 1E 64 00 00 00 00]  // 运动速度100mm/min

步骤3：MCU设置位置参数（仅设置，不启动）
CAN1 → 驱动器: ID=0x601, Data=[2F 60 60 00 01 00 00 00]  // 设置位置模式
CAN1 → 驱动器: ID=0x601, Data=[23 81 60 00 04 00 00 00]  // 设置轮廓速度4rpm
CAN1 → 驱动器: ID=0x601, Data=[23 7A 60 00 40 1F 00 00]  // 设置目标位置8000脉冲

步骤4：上位机发送启动命令
上位机 → CAN2: ID=0x416, Data=[00 00 10 01 00 00 00 00]
说明：CMD_START启动运动

步骤5：MCU启动位置运动
CAN1 → 驱动器: ID=0x601, Data=[2B 40 60 00 1F 00 00 00]  // 启动运动

步骤6：驱动器执行位置运动
驱动器 → CAN1: ID=0x181, Data=[47 00 A0 0F 00 00 04 00]
说明：运动到位置4000脉冲，速度4rpm
```

### 8.4 暂停/恢复控制流程（新增功能）
```
步骤1：运动中暂停
上位机 → CAN2: ID=0x416, Data=[00 00 10 02 00 00 00 00]
说明：CMD_PAUSE暂停运动
CAN1 → 驱动器: ID=0x601, Data=[2B 40 60 00 0F 00 00 00]  // 停止但保持使能

步骤2：恢复运动
上位机 → CAN2: ID=0x416, Data=[00 00 10 03 00 00 00 00]
说明：CMD_RESUME恢复运动  
CAN1 → 驱动器: ID=0x601, Data=[2B 40 60 00 1F 00 00 00]  // 恢复运动
```

### 8.3 事件标志数据流图
```
上位机                CAN2              MCU内部            CAN1              驱动器
  |                   |                   |                 |                  |
  |-- 0x416: [命令数据] ---------->|                 |                  |
  |                   |                   |                 |                  |  
  |<----------- 0x561: [回传确认] --|                 |                  |
  |                   |                   |                 |                  |
  |                   | Protocol_Data更新+设置Change_Flags |                  |
  |                   |                   |                 |                  |
  |                   |                   |检测标志-- 0x201: [驱动器命令] ---->|
  |                   |                   |                 |                  |
  |                   |                   |清除标志<-- 0x181: [状态反馈] -----|
  |                   |                   |                 |                  |
  |可查询状态              | Protocol_Data状态更新         |                  |
```

---

## 9. 事件标志架构优势分析

### 9.1 内存使用对比
```c
// 原始静态变量方案：
static uint8_t last_motor_command;     // 1 byte
static uint8_t last_motor_mode;        // 1 byte
static int32_t last_position_target;   // 4 bytes
static int16_t last_velocity_target;   // 2 bytes
// 总计：8 bytes

// 事件标志方案：
volatile Protocol_Change_Flags_t Change_Flags;  // 1 byte
// 总计：1 byte（节省了7字节）
```

### 9.2 执行效率对比
```c
// 原始方案：每次都要比较多个字段
if (Protocol_Data.Motor_Command != last_motor_command) { /* 处理 */ }
if (Protocol_Data.Motor_Mode != last_motor_mode) { /* 处理 */ }
if (Protocol_Data.Motor_Position_Target != last_position_target) { /* 处理 */ }
if (Protocol_Data.Motor_Velocity_Target != last_velocity_target) { /* 处理 */ }

// 事件标志：只检查设置的标志位，更高效
if (Change_Flags.bits.command_changed) { /* 处理 */ }
if (Change_Flags.bits.mode_changed) { /* 处理 */ }
if (Change_Flags.bits.position_changed) { /* 处理 */ }
if (Change_Flags.bits.velocity_changed) { /* 处理 */ }
```

### 9.3 调试便利性
```c
// 可以通过一个字节直观查看所有标志状态
printf("Change Flags: 0x%02X\n", Change_Flags.byte);
// 输出: Change Flags: 0x05  (表示command_changed和position_changed被设置)

// 单独查看标志位
if (Change_Flags.bits.command_changed) {
    printf("Command changed!\n");
}
```

---

## 10. 系统配置参数

### 10.1 CAN1硬件参数
| 参数 | 值 | 说明 |
|------|----|----|
| 波特率 | 500Kbps | CANopen标准速率 |
| CAN引脚 | PB8(RX), PB9(TX) | STM32F429引脚 |
| 系统时钟 | 180MHz | 主系统时钟 |
| APB1时钟 | 45MHz | CAN外设时钟源 |
| 预分频器 | 9 | 45MHz/9/(1+8+1)=500kbps |

### 10.2 事件标志参数
| 参数 | 值 | 说明 |
|------|----|----|
| 标志位数量 | 4 | 可扩展至8个 |
| 内存占用 | 1字节 | 比原方案节省7字节 |
| 响应延迟 | 1个主循环周期 | 通常1ms |
| 并发安全 | volatile | 中断安全访问 |

---

## 11. 总结

### 11.1 事件标志架构核心特点
- **内存高效**: 仅用1字节替代8字节静态变量，节省87.5%内存
- **单次执行保证**: 每个命令只执行一次，避免重复处理
- **实时响应**: 标志设置后立即在下个主循环处理，延迟仅1ms
- **逻辑清晰**: 每个事件独立，易于理解和调试
- **裸机优化**: 专为无操作系统环境设计，简单高效

### 11.2 适用场景
- **裸机系统**: STM32等单片机无操作系统环境
- **实时控制**: 需要快速响应的运动控制应用
- **资源受限**: 内存和CPU资源有限的嵌入式系统
- **简单可靠**: 要求代码简单、可靠的工业应用

### 11.3 技术优势
- ✅ 单次执行保证：每个命令只执行一次
- ✅ 实时响应：新命令立即设置标志，下个循环即处理
- ✅ 简化调试：可通过Change_Flags.byte直观查看所有标志状态
- ✅ 易于扩展：新增功能只需添加新标志位
- ✅ 中断安全：使用volatile确保中断环境下的数据一致性

### 11.4 核心流程
**事件标志驱动流程**:
```
CAN2接收上位机消息 → 解析并更新Protocol_Data → 设置Change_Flags → CAN1检测标志 → 发送驱动器命令 → 清除标志
```

### 11.5 实际应用建议
1. 在CAN2解析函数中调用`CAN1_Set_Change_Flag()`
2. 在主循环中调用`CAN1_Main_Loop_Task()`
3. 可通过`Change_Flags.byte`监控所有标志状态
4. 根据实际需求可扩展更多标志位（最多8个）

**适用于与Technosoft iPOS等CANopen驱动器的裸机系统控制场景。**

---
*文档版本: V2.0 事件标志架构版*
*最后更新: 2024年*