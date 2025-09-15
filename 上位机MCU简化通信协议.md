# 上位机与MCU简化通信协议定义

## 1. 协议概述

### 1.1 通信架构
```
上位机 ←[CAN2:PB5/PB6]→ STM32F429ZET6 ←[CAN1:PB8/PB9]→ 电机驱动器(CANopen)
```

### 1.2 协议设计原则
- **简化控制**: 上位机只需发送高级控制指令
- **MCU代理**: MCU负责与驱动器的复杂CANopen通信
- **状态反馈**: 提供必要的运行状态和位置信息
- **易于使用**: 上位机无需了解CANopen细节

### 1.3 CAN ID定义

| 通信方向 | CAN ID | 说明 |
|----------|--------|------|
| 上位机→MCU控制指令 | 0x416 | SC→G控制指令 |
| MCU→上位机应答数据 | 0x561 | G→SC立即应答 |
| MCU→上位机主动数据 | 0x461 | G→SC状态上报 |

### 1.4 数据包格式

```c
// CAN数据包标准格式 (8字节)
// Data[0-1]: 协议地址 (小端序)
// Data[2]:   命令类型 (0x10=1字节, 0x1E=2字节, 0x1F=4字节)
// Data[3-7]: 数据内容区域
```

## 2. 简化协议表格

根据上位机实际需求，定义以下简化协议项：

| 序号 | 操作项 | 操控形式 | 功能说明 | 数据大小 | 字节大小 | 协议地址 | 十六进制 |
|------|--------|----------|----------|----------|----------|----------|-----------|
| 1 | Motor.Command | 读写 | 电机控制指令 | U8 | 1 | 0 | 0x00 |
| 2 | Motor.Mode | 读写 | 电机工作模式 | U8 | 1 | 1 | 0x01 |
| 3 | Motor.State | 只读 | 电机运行状态 | U8 | 1 | 2 | 0x02 |
| 4 | Motor.Position_Target | 读写 | 目标位置 | I32 | 4 | 3 | 0x03 |
| 5 | Motor.Position_Actual | 只读 | 当前实际位置 | I32 | 4 | 7 | 0x07 |
| 6 | Motor.Velocity_Target | 读写 | 目标速度 | I16 | 2 | 11 | 0x0B |
| 7 | Motor.Velocity_Actual | 只读 | 当前实际速度 | I16 | 2 | 13 | 0x0D |
| 8 | System.Status | 只读 | 系统状态 | U8 | 1 | 15 | 0x0F |
| 9 | System.Error | 只读 | 系统错误代码 | U16 | 2 | 16 | 0x10 |

## 3. 协议数据结构定义

```c
#pragma pack(1)
typedef struct
{
    // ========== 基本控制指令 (地址0-2) ==========
    uint8_t  Motor_Command;             // 地址0  - RW - 电机控制指令
    uint8_t  Motor_Mode;                // 地址1  - RW - 电机工作模式
    uint8_t  Motor_State;               // 地址2  - RO - 电机运行状态
    
    // ========== 位置控制 (地址3-10) ==========
    int32_t  Motor_Position_Target;     // 地址3  - RW - 目标位置 (单位: mm*100)
    int32_t  Motor_Position_Actual;     // 地址7  - RO - 当前位置 (单位: mm*100)
    
    // ========== 速度控制 (地址11-14) ==========
    int16_t  Motor_Velocity_Target;     // 地址11 - RW - 目标速度 (单位: mm/min)
    int16_t  Motor_Velocity_Actual;     // 地址13 - RO - 当前速度 (单位: mm/min)
    
    // ========== 系统状态 (地址15-17) ==========
    uint8_t  System_Status;             // 地址15 - RO - 系统状态
    uint16_t System_Error;              // 地址16 - RO - 系统错误代码
    
} Motor_Simple_Protocol_Data_Structure;
#pragma pack()
```

## 4. 协议地址枚举定义

```c
typedef enum
{
    // ========== 基本控制指令 ==========
    MOTOR_COMMAND = 0,                  // RW - 电机控制指令
    MOTOR_MODE = 1,                     // RW - 电机工作模式
    MOTOR_STATE = 2,                    // RO - 电机运行状态
    
    // ========== 位置控制 ==========
    MOTOR_POSITION_TARGET = 3,          // RW - 目标位置 (地址3-6)
    MOTOR_POSITION_ACTUAL = 7,          // RO - 当前位置 (地址7-10)
    
    // ========== 速度控制 ==========
    MOTOR_VELOCITY_TARGET = 11,         // RW - 目标速度 (地址11-12)
    MOTOR_VELOCITY_ACTUAL = 13,         // RO - 当前速度 (地址13-14)
    
    // ========== 系统状态 ==========
    SYSTEM_STATUS = 15,                 // RO - 系统状态
    SYSTEM_ERROR = 16                   // RO - 系统错误代码 (地址16-17)
    
} Motor_Simple_Protocol_Address_Enum;
```

## 5. 数据类型和取值说明

### 5.1 电机控制指令

#### Motor_Command (地址0)
```c
#define CMD_STOP           0    // 停止电机
#define CMD_START          1    // 启动电机
#define CMD_PAUSE          2    // 暂停运动
#define CMD_RESUME         3    // 恢复运动
#define CMD_RESET          4    // 复位电机
#define CMD_HOME           5    // 回零操作
#define CMD_EMERGENCY_STOP 6    // 紧急停止
```

#### Motor_Mode (地址1)
```c
#define MODE_POSITION      1    // 位置控制模式
#define MODE_VELOCITY      2    // 速度控制模式
#define MODE_JOG           3    // 点动模式
#define MODE_HOME          4    // 回零模式
```

#### Motor_State (地址2)
```c
#define STATE_STOPPED      0    // 电机停止
#define STATE_RUNNING      1    // 电机运行中
#define STATE_PAUSED       2    // 电机暂停
#define STATE_HOMING       3    // 回零中
#define STATE_ERROR        4    // 电机错误
#define STATE_READY        5    // 准备就绪
```

### 5.2 系统状态

#### System_Status (地址15)
```c
#define SYS_INITIALIZING   0    // 系统初始化中
#define SYS_READY          1    // 系统就绪
#define SYS_RUNNING        2    // 系统运行中
#define SYS_ERROR          3    // 系统错误
#define SYS_MAINTENANCE    4    // 维护模式
```

### 5.3 错误代码定义

#### System_Error (地址16)
```c
#define ERROR_NONE              0x0000  // 无错误
#define ERROR_COMMUNICATION     0x0001  // 通信错误
#define ERROR_MOTOR_FAULT       0x0002  // 电机故障
#define ERROR_POSITION_LIMIT    0x0004  // 位置限制
#define ERROR_VELOCITY_LIMIT    0x0008  // 速度限制
#define ERROR_EMERGENCY_STOP    0x0010  // 紧急停止
#define ERROR_HOME_FAILED       0x0020  // 回零失败
#define ERROR_TIMEOUT           0x0040  // 操作超时
#define ERROR_PARAMETER_ERROR   0x0080  // 参数错误
```

### 5.4 单位定义

#### 位置单位
- **mm × 100** (0.01mm精度)
- 例: 12345 = 123.45mm

#### 速度单位
- **mm/min** (毫米/分钟)
- 例: 1000 = 1000mm/min = 1m/min

## 6. 通信示例

### 6.1 电机启动序列
```c
// 步骤1: 设置位置模式
// 上位机发送: ID=0x416, Data=[01 00 10 01 00 00 00 00]
// 地址0x01, 命令0x10(1字节), 数据0x01(位置模式)
// MCU应答:   ID=0x561, Data=[01 00 10 01 00 00 00 00] (原数据回传)

// 步骤2: 启动电机
// 上位机发送: ID=0x416, Data=[00 00 10 01 00 00 00 00]
// 地址0x00, 命令0x10(1字节), 数据0x01(启动指令)
// MCU应答:   ID=0x561, Data=[00 00 10 01 00 00 00 00] (原数据回传)
```

### 6.2 位置控制
```c
// 设置目标位置为 100.00mm (10000)
// 上位机发送: ID=0x416, Data=[03 00 1F 10 27 00 00 00]
// 地址0x03, 命令0x1F(4字节), 数据0x00002710(10000 = 100.00mm)
// MCU应答:   ID=0x561, Data=[03 00 1F 10 27 00 00 00] (原数据回传)

// 设置目标速度为 500mm/min
// 上位机发送: ID=0x416, Data=[0B 00 1E F4 01 00 00 00]
// 地址0x0B, 命令0x1E(2字节), 数据0x01F4(500mm/min)
// MCU应答:   ID=0x561, Data=[0B 00 1E F4 01 00 00 00] (原数据回传)
```

### 6.3 状态监控
```c
// MCU主动发送当前位置: ID=0x461, Data=[07 00 1F 20 4E 00 00 00]
// 地址0x07, 命令0x1F(4字节), 数据0x00004E20(20000 = 200.00mm)

// MCU主动发送电机状态: ID=0x461, Data=[02 00 10 01 00 00 00 00]
// 地址0x02, 命令0x10(1字节), 数据0x01(运行中)

// MCU主动发送当前速度: ID=0x461, Data=[0D 00 1E 2C 01 00 00 00]
// 地址0x0D, 命令0x1E(2字节), 数据0x012C(300mm/min)
```

### 6.4 回零操作
```c
// 步骤1: 设置回零模式
// 上位机发送: ID=0x416, Data=[01 00 10 04 00 00 00 00]
// 地址0x01, 命令0x10(1字节), 数据0x04(回零模式)
// MCU应答:   ID=0x561, Data=[01 00 10 04 00 00 00 00] (原数据回传)

// 步骤2: 执行回零指令
// 上位机发送: ID=0x416, Data=[00 00 10 05 00 00 00 00]
// 地址0x00, 命令0x10(1字节), 数据0x05(回零指令)
// MCU应答:   ID=0x561, Data=[00 00 10 05 00 00 00 00] (原数据回传)

// MCU状态反馈: ID=0x461, Data=[02 00 10 03 00 00 00 00]
// 地址0x02, 命令0x10(1字节), 数据0x03(回零中)
```

### 6.5 错误处理
```c
// 查询系统错误
// MCU主动发送: ID=0x461, Data=[10 00 1E 02 00 00 00 00]
// 地址0x10, 命令0x1E(2字节), 数据0x0002(电机故障)

// 复位错误
// 上位机发送: ID=0x416, Data=[00 00 10 04 00 00 00 00]
// 地址0x00, 命令0x10(1字节), 数据0x04(复位指令)
// MCU应答:   ID=0x561, Data=[00 00 10 04 00 00 00 00] (原数据回传)
```

## 7. MCU实现说明

### 7.1 指令处理流程
1. **接收上位机指令** → CAN2接收处理
2. **解析简化协议** → 提取控制参数
3. **转换为CANopen指令** → 根据驱动器要求转换
4. **执行CANopen通信** → 通过CAN1与驱动器通信
5. **状态反馈** → 定期向上位机报告状态

### 7.2 状态映射
MCU负责将复杂的CANopen状态机状态映射为简化的状态值:
- CANopen状态机 → Motor_State简化状态
- CANopen错误代码 → System_Error简化错误
- CANopen位置单位 → mm×100用户单位

### 7.3 自动功能
- **自动初始化**: 系统上电自动完成驱动器初始化
- **自动监控**: 定期查询驱动器状态并反馈给上位机
- **错误处理**: 自动处理常见错误并提供恢复建议
- **安全保护**: 集成安全限制和保护逻辑

## 8. 协议优势

1. **简化操作**: 上位机只需关注基本的启动/停止/位置设置
2. **隐藏复杂性**: MCU处理所有CANopen协议细节
3. **用户友好**: 使用物理单位(mm, mm/min)而非驱动器原始单位
4. **易于集成**: 标准的CAN通信接口，便于上位机集成
5. **可扩展**: 保留扩展空间，可根据需要添加更多功能

本协议专注于上位机的实际需求，提供最简洁有效的电机控制接口。