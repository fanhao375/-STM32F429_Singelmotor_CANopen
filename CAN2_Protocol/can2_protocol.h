/**
 * @file can2_protocol.h
 * @brief CAN2通信协议头文件 - 上位机与MCU通信
 * @version 1.0
 * @date 2024
 */

#ifndef CAN2_PROTOCOL_H
#define CAN2_PROTOCOL_H

#include "stm32f4xx_hal.h"
#include <string.h>
#include <stdint.h>

/* ========== CAN ID定义 ========== */
#define SC_TO_MCU_CONTROL_ID    0x416   /* SC→MCU控制指令 */
#define MCU_TO_SC_RESPONSE_ID   0x561   /* MCU→SC应答数据 */
#define MCU_TO_SC_DATA_ID       0x461   /* MCU→SC主动数据 */

/* ========== 命令类型定义 ========== */
#define CMD_TYPE_U8             0x10     /* 1字节数据 */
#define CMD_TYPE_U16            0x1E     /* 2字节数据 */
#define CMD_TYPE_U32            0x1F     /* 4字节数据 */
#define CMD_TYPE_READ           0x20     /* 读取请求 */

/* ========== 缓冲区大小 ========== */
#define CAN_RX_BUFFER_SIZE      32       /* 接收缓冲区大小 */

/* ========== 控制指令定义 ========== */
#define CMD_STOP                0        /* 停止电机 */
#define CMD_START               1        /* 启动电机 */
#define CMD_PAUSE               2        /* 暂停运动 */
#define CMD_RESUME              3        /* 恢复运动 */
#define CMD_RESET               4        /* 复位电机 */
#define CMD_HOME                5        /* 回零操作 */
#define CMD_EMERGENCY_STOP      6        /* 紧急停止 */
#define CMD_ENABLE              7        /* 使能电机 (仅使能，不启动运动) */

/* ========== 工作模式定义 ========== */
#define MODE_POSITION           1        /* 位置控制模式 */
#define MODE_VELOCITY           2        /* 速度控制模式 */
#define MODE_JOG                3        /* 点动模式 */
#define MODE_HOME               4        /* 回零模式 */

/* ========== 状态定义 ========== */
#define STATE_STOPPED           0        /* 电机停止 */
#define STATE_RUNNING           1        /* 电机运行中 */
#define STATE_PAUSED            2        /* 电机暂停 */
#define STATE_HOMING            3        /* 回零中 */
#define STATE_ERROR             4        /* 电机错误 */
#define STATE_READY             5        /* 准备就绪 */

/* ========== 系统状态定义 ========== */
#define SYS_INITIALIZING        0        /* 系统初始化中 */
#define SYS_READY               1        /* 系统就绪 */
#define SYS_RUNNING             2        /* 系统运行中 */
#define SYS_ERROR               3        /* 系统错误 */
#define SYS_STOPPED             4        /* 系统停止 */

/* ========== CANopen状态定义 ========== */
#define STATE_NOT_READY         0        /* 未准备好 */
#define STATE_DISABLED          1        /* 禁用 */
#define STATE_STOPPING          2        /* 停止中 */
#define STATE_UNKNOWN           255      /* 未知状态 */

/* ========== 错误码定义 ========== */
#define ERROR_COMMUNICATION     0x0001   /* 通信错误 */
#define ERROR_MOTOR_FAULT       0x0002   /* 电机故障 */

/* ========== 协议地址枚举 ========== */
typedef enum
{
    /* 基本控制 */
    MOTOR_COMMAND = 0,                  /* RW - 电机控制指令 */
    MOTOR_MODE = 1,                     /* RW - 电机工作模式 */
    MOTOR_STATE = 2,                    /* RO - 电机运行状态 */
    
    /* 位置控制 */
    MOTOR_POSITION_TARGET = 3,          /* RW - 目标位置 (地址3-6) */
    MOTOR_POSITION_ACTUAL = 7,          /* RO - 当前位置 (地址7-10) */
    
    /* 速度控制 */
    MOTOR_VELOCITY_TARGET = 11,         /* RW - 目标速度 (地址11-12) */
    MOTOR_VELOCITY_ACTUAL = 13,         /* RO - 当前速度 (地址13-14) */
    
    /* 系统状态 */
    SYSTEM_STATUS = 15,                 /* RO - 系统状态 */
    SYSTEM_ERROR = 16                   /* RO - 系统错误代码 (地址16-17) */
    
} Protocol_Address_t;

/* ========== 协议数据结构 ========== */
#pragma pack(1)
typedef struct
{
    /* 基本控制指令 (地址0-2) */
    uint8_t  Motor_Command;             /* 地址0 - RW - 电机控制指令 */
    uint8_t  Motor_Mode;                /* 地址1 - RW - 电机工作模式 */
    uint8_t  Motor_State;               /* 地址2 - RO - 电机运行状态 */
    
    /* 位置控制 (地址3-10) */
    int32_t  Motor_Position_Target;     /* 地址3-6 - RW - 目标位置 (单位: mm*100) */
    int32_t  Motor_Position_Actual;     /* 地址7-10 - RO - 当前位置 (单位: mm*100) */
    
    /* 速度控制 (地址11-14) */
    int16_t  Motor_Velocity_Target;     /* 地址11-12 - RW - 目标速度 (单位: mm/min) */
    int16_t  Motor_Velocity_Actual;     /* 地址13-14 - RO - 当前速度 (单位: mm/min) */
    
    /* 系统状态 (地址15-17) */
    uint8_t  System_Status;             /* 地址15 - RO - 系统状态 */
    uint16_t System_Error;              /* 地址16-17 - RO - 系统错误代码 */
    
} Motor_Protocol_Data_t;
#pragma pack()

/* ========== CAN消息结构 ========== */
typedef struct {
    CAN_RxHeaderTypeDef header;         /* HAL库CAN接收头 */
    uint8_t data[8];                    /* 数据内容 */
} CAN_RxMessage_t;

/* ========== 环形缓冲区结构 ========== */
typedef struct {
    CAN_RxMessage_t buffer[CAN_RX_BUFFER_SIZE];  /* 消息缓冲区 */
    volatile uint8_t write_index;       /* 写入索引 (中断修改) */
    volatile uint8_t read_index;        /* 读取索引 (主循环修改) */
    volatile uint8_t data_count;        /* 数据计数 (两边都修改) */
    volatile uint8_t new_data_flag;     /* 新数据标志 (中断设置) */
    volatile uint32_t overflow_count;   /* 溢出计数 (中断修改) */
} CAN_RxBuffer_t;

/* ========== 通信统计结构 ========== */
typedef struct {
    /* 接收统计 */
    uint32_t IRQ_Entry_Count;           /* 中断进入次数 */
    uint32_t Message_Received_Count;    /* 接收消息计数 */
    uint32_t Message_Cached_Count;      /* 缓存成功计数 */
    uint32_t Message_Filtered_Count;    /* ID过滤掉的消息计数 */
    
    /* 处理统计 */
    uint32_t Message_Process_Count;     /* 消息处理计数 */
    uint32_t Message_Parse_Count;       /* 进入解析函数计数 */
    uint32_t Message_Response_Count;    /* 应答发送计数 */
    
    /* 错误统计 */
    uint32_t Send_Error_Count;          /* 发送错误计数 */
    uint32_t Invalid_Address_Count;     /* 无效地址计数 */
    uint32_t Buffer_Overflow_Count;     /* 缓冲区溢出计数 */
    uint32_t FIFO_Overrun_Count;        /* 硬件FIFO溢出计数 */
} System_Statistics_t;

/* ========== 全局变量声明 ========== */
extern CAN_HandleTypeDef hcan2;
extern CAN_RxBuffer_t CAN_RxBuffer;
extern Motor_Protocol_Data_t Protocol_Data;
extern System_Statistics_t System_Statistics;

/* ========== 函数声明 ========== */

/* 初始化函数 */
HAL_StatusTypeDef CAN2_Protocol_Init(void);

/* 主循环处理函数 */
void CAN_Process_Buffer(void);

/* 内部函数 */
void CAN_Message_Dispatch(CAN_RxMessage_t* received_msg);
void CAN_Send_Response(CAN_RxMessage_t* received_msg);
void Protocol_Write_Data(uint16_t address, uint8_t command_type, uint8_t* data_payload);
uint16_t Generate_Response_ID(uint16_t received_id);

/* 事件标志接口函数 */
void CAN2_Set_Protocol_Change_Flag(uint16_t address, uint32_t new_value);

#endif /* CAN2_PROTOCOL_H */
