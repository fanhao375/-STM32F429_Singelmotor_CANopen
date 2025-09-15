#ifndef CAN1_PROTOCOL_H
#define CAN1_PROTOCOL_H

#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "../CAN2_Protocol/can2_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

// =============================================================================
// 事件标志核心定义（裸机系统优化版）
// =============================================================================

// 事件标志联合体定义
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
extern volatile Protocol_Change_Flags_t Change_Flags;

// =============================================================================
// CAN1消息缓存定义
// =============================================================================

// CAN1消息结构体
typedef struct {
    uint32_t id;
    uint8_t dlc;
    uint8_t data[8];
} CAN1_Message_t;

// CAN1环形缓冲区配置
#define CAN1_BUFFER_SIZE 32
extern CAN1_Message_t CAN1_RX_Buffer[CAN1_BUFFER_SIZE];
extern volatile uint8_t CAN1_RX_Write_Index;
extern volatile uint8_t CAN1_RX_Read_Index;
extern volatile uint8_t CAN1_RX_Count;

// =============================================================================
// CANopen常量定义
// =============================================================================

// 节点ID配置
#define CAN1_NODE_ID            1       // 默认驱动器节点ID

// CANopen功能码
#define COB_ID_NMT              0x000   // NMT命令ID (固定)
#define COB_ID_TPDO1_BASE       0x180   // TPDO1基础ID
#define COB_ID_RPDO1_BASE       0x200   // RPDO1基础ID  
#define COB_ID_SDO_TX_BASE      0x600   // SDO发送基础ID
#define COB_ID_SDO_RX_BASE      0x580   // SDO接收基础ID
#define COB_ID_EMERGENCY_BASE   0x080   // 紧急报文基础ID
#define COB_ID_HEARTBEAT_BASE   0x700   // 心跳基础ID

// CiA 402 控制字定义
#define CTRL_SHUTDOWN           0x0006  // 关闭
#define CTRL_SWITCH_ON          0x0007  // 打开
#define CTRL_ENABLE_OPERATION   0x000F  // 使能操作
#define CTRL_DISABLE_OPERATION  0x0007  // 禁用操作
#define CTRL_QUICK_STOP         0x0002  // 快速停止
#define CTRL_NEW_SET_POINT      0x001F  // 新设定点

// CiA 402 操作模式定义
#define MODE_PROFILE_POSITION   1       // 轮廓位置模式
#define MODE_PROFILE_VELOCITY   3       // 轮廓速度模式
#define MODE_HOMING            6        // 回零模式

// NMT命令定义
#define NMT_START_REMOTE_NODE   0x01    // 启动远程节点
#define NMT_STOP_REMOTE_NODE    0x02    // 停止远程节点
#define NMT_ENTER_PREOP         0x80    // 进入预操作状态
#define NMT_RESET_NODE          0x81    // 重置节点
#define NMT_RESET_COMM          0x82    // 重置通信

// SDO命令定义
#define SDO_CMD_WRITE_4BYTE     0x23    // 写4字节
#define SDO_CMD_WRITE_2BYTE     0x2B    // 写2字节  
#define SDO_CMD_WRITE_1BYTE     0x2F    // 写1字节
#define SDO_CMD_READ            0x40    // 读取请求
#define SDO_RESP_SUCCESS        0x60    // 写入成功响应

// =============================================================================
// 单位转换参数
// =============================================================================

// 机械参数配置
#define ENCODER_RESOLUTION      4000    // 编码器分辨率
#define LEADSCREW_PITCH         5       // 丝杠螺距(mm/圈)
#define PULSES_PER_MM           (ENCODER_RESOLUTION / LEADSCREW_PITCH)

// =============================================================================
// CAN1统计信息结构
// =============================================================================

typedef struct {
    // 消息统计
    uint32_t messages_received;         // 接收消息总数
    uint32_t messages_processed;        // 处理消息总数
    uint32_t buffer_overrun;           // 缓冲区溢出次数
    uint32_t unknown_messages;         // 未知消息类型
    
    // 分类统计
    uint32_t pdo_received;             // PDO接收计数
    uint32_t sdo_received;             // SDO接收计数
    uint32_t emergency_received;        // 紧急报文接收计数
    uint32_t heartbeat_received;        // 心跳接收计数
    
    // SDO统计
    uint32_t sdo_write_success;        // SDO写入成功计数
    uint32_t sdo_write_error;          // SDO写入错误计数
    
    // 命令统计
    uint32_t command_changes;          // 命令变化次数
    uint32_t mode_changes;             // 模式变化次数
    uint32_t position_commands;        // 位置命令次数
    uint32_t velocity_commands;        // 速度命令次数
    
    // 系统状态
    uint8_t Motor_Online;              // 电机在线状态
    uint32_t Last_Heartbeat_Time;      // 最后心跳时间
} CAN1_Statistics_t;

extern CAN1_Statistics_t CAN1_Statistics;

// =============================================================================
// 外部依赖接口（需要其他模块提供）
// =============================================================================

// Protocol_Data结构体（由CAN2模块定义）
extern Motor_Protocol_Data_t Protocol_Data;

// CAN句柄（由HAL生成）
extern CAN_HandleTypeDef hcan1;

// =============================================================================
// 函数声明
// =============================================================================

// 初始化和配置函数
void CAN1_Simple_Init(void);
void CAN1_Init_Statistics(void);

// 事件标志核心函数
void CAN2_Set_Protocol_Change_Flag(uint16_t address, uint32_t value);
void CAN1_Monitor_Protocol_Changes(void);

// 消息处理函数
void CAN1_Process_Received_Messages(void);
void CAN1_Process_Status_Feedback(uint8_t node_id, uint8_t* rx_data);
void CAN1_Process_SDO_Response(uint8_t node_id, uint8_t* rx_data);
void CAN1_Process_Emergency(uint8_t node_id, uint8_t* rx_data);
void CAN1_Process_Heartbeat_Simple(uint8_t node_id, uint8_t* rx_data);

// 控制命令函数
void CAN1_Send_Control_Command(uint8_t node_id, uint16_t controlword, int32_t target_position);
void CAN1_Motor_Enable(uint8_t node_id);
void CAN1_Motor_Disable(uint8_t node_id);
void CAN1_Motor_Emergency_Stop(uint8_t node_id);

// NMT状态管理函数
void CAN1_Send_NMT_Start(uint8_t node_id);
void CAN1_Send_NMT_Stop(uint8_t node_id);
void CAN1_Send_NMT_Reset(uint8_t node_id);

// SDO通信函数 (根据数据长度分别实现)
void CAN1_Send_SDO_Write_1Byte(uint8_t node_id, uint16_t index, uint8_t subindex, uint8_t data);
void CAN1_Send_SDO_Write_2Byte(uint8_t node_id, uint16_t index, uint8_t subindex, uint16_t data);
void CAN1_Send_SDO_Write_4Byte(uint8_t node_id, uint16_t index, uint8_t subindex, uint32_t data);
void CAN1_Send_SDO_Write_Simple(uint8_t node_id, uint16_t index, uint8_t subindex, uint32_t data);

// 运动控制函数
void CAN1_Move_To_Position(uint8_t node_id, int32_t target_position_mm100, uint16_t velocity_mmmin);
void CAN1_Send_Velocity_Command(uint8_t node_id, int32_t target_velocity);

// 运动启动函数
void CAN1_Start_Motion(uint8_t node_id);
void CAN1_Stop_Motion(uint8_t node_id);

// 单位转换函数
int32_t mm100_to_pulses(int32_t position_mm100);
int32_t pulses_to_mm100(int32_t position_pulses);
int32_t mmmin_to_rpm(int16_t velocity_mmmin);
int16_t rpm_to_mmmin(int32_t velocity_rpm);

// 状态转换函数
uint8_t Convert_CIA402_State(uint16_t statusword);

// 辅助函数
void CAN1_Check_Communication_Timeout(void);
HAL_StatusTypeDef CAN1_Add_To_Send_Queue(CAN1_Message_t* msg);

// 主循环任务函数
void CAN1_Main_Loop_Task(void);

// CAN1接收处理函数
void CAN1_RxFifo0_Handler(CAN_HandleTypeDef *hcan);

// 事件标志设置函数
void CAN1_Set_Change_Flag(uint16_t address, uint32_t value);

#ifdef __cplusplus
}
#endif

#endif /* CAN1_PROTOCOL_H */
