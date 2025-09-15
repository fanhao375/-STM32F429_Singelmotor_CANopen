# CAN盒仿真测试步骤文档

## 目录
1. [测试环境准备](#测试环境准备)
2. [测试原理说明](#测试原理说明)
3. [基础测试步骤](#基础测试步骤)
4. [完整状态机测试](#完整状态机测试)
5. [故障测试](#故障测试)
6. [性能测试](#性能测试)
7. [调试技巧](#调试技巧)
8. [常见问题](#常见问题)

---

## 🔥 快速参考：双路CAN盒角色分配

| CAN盒通道 | 连接总线 | 模拟对象 | 发送消息类型 | 主要ID |
|-----------|----------|----------|--------------|---------|
| **通道1** | CAN1 (PB8/PB9) | **驱动器** | TPDO1, 心跳, SDO响应, 紧急报文 | 0x181, 0x701, 0x581, 0x081 |
| **通道2** | CAN2 (PB5/PB6) | **上位机** | 上位机协议命令 | 0x416, 0x516, 0x616 |

### ⚡ 完整的CAN消息序列示例：

**位置控制完整流程：**
```bash
# 1. 上位机命令 (通道2发送)
0x416: [00 01 10 01 00 00 00 00]  # 设置位置模式
0x416: [00 03 1F E8 03 00 00 00]  # 设置位置目标1000(10mm)

# 2. MCU发送的CAN1消息 (通道1监听)
0x601: [23 60 60 00 01 00 00 00]  # SDO: 设置轮廓位置模式
0x601: [23 81 60 00 XX XX XX XX]  # SDO: 设置轮廓速度
0x201: [1F 00 40 1F 00 00 00 00]  # RPDO: 启动位置运动

# 3. 驱动器响应 (通道1发送)
0x181: [47 00 40 1F 00 00 64 00]  # TPDO: 位置反馈
```

**速度控制完整流程：**
```bash
# 1. 上位机命令 (通道2发送)
0x416: [00 01 10 02 00 00 00 00]  # 设置速度模式
0x416: [00 0B 1E 64 00 00 00 00]  # 设置速度目标100mm/min

# 2. MCU发送的CAN1消息 (通道1监听)
0x601: [23 60 60 00 03 00 00 00]  # SDO: 设置轮廓速度模式
0x601: [23 FF 60 00 04 00 00 00]  # SDO: 设置目标速度4rpm

# 3. 驱动器响应 (通道1发送)
0x181: [47 00 00 00 00 00 04 00]  # TPDO: 速度反馈
```

### ⚡ 解决当前问题的最小测试：
```bash
# 通道1发送 (解决通信超时)
0x701: [00]  # 心跳，每秒发送

# 通道1发送 (解决状态错误)  
0x181: [47 00 00 00 00 00 00 00]  # 使能成功状态
```

---

## 测试环境准备

### 硬件连接
- **STM32F429开发板**：
  - CAN1接口 (PB8/PB9) ← 连接驱动器
  - CAN2接口 (PB5/PB6) ← 连接上位机
- **CAN盒双路设置**：
  - **CAN盒通道1** → 连接CAN1总线 (PB8/PB9) **模拟驱动器**
  - **CAN盒通道2** → 连接CAN2总线 (PB5/PB6) **模拟上位机**
- **CAN终端电阻** (120Ω) 每条总线两端各一个
- **电源** 确保开发板和CAN盒供电稳定

### CAN盒设置
```
通道1 (模拟驱动器):
  波特率：500Kbps
  工作模式：正常模式
  
通道2 (模拟上位机):  
  波特率：500Kbps
  工作模式：正常模式
```

### Keil调试设置
- 开启实时调试模式
- 监控以下变量：
  - `Protocol_Data.System_Status`
  - `Protocol_Data.System_Error`
  - `Protocol_Data.Motor_State`
  - `Protocol_Data.Motor_Command`
  - `CAN1_Statistics`

---

## 测试原理说明

### CAN消息ID定义
| 消息类型 | 基础ID | 计算公式 | 节点ID=1时的ID |
|----------|--------|----------|----------------|
| NMT命令 | 0x000 | 固定ID | 0x000 |
| RPDO1 (MCU→驱动器) | 0x200 | 0x200 + NodeID | 0x201 |
| TPDO1 (驱动器→MCU) | 0x180 | 0x180 + NodeID | 0x181 |
| SDO请求 (MCU→驱动器) | 0x600 | 0x600 + NodeID | 0x601 |
| SDO响应 (驱动器→MCU) | 0x580 | 0x580 + NodeID | 0x581 |
| 紧急报文 | 0x080 | 0x080 + NodeID | 0x081 |
| 心跳报文 | 0x700 | 0x700 + NodeID | 0x701 |

### CAN2协议数据包格式（上位机→MCU）
```
CAN ID: 0x416
数据格式（8字节）:
Byte 0-1: 协议地址 (大端序)
Byte 2:   命令类型 (CMD_TYPE_U8=0x10, CMD_TYPE_U16=0x1E, CMD_TYPE_U32=0x1F)
Byte 3-7: 数据负载 (小端序)

示例：
[00 03 1F E8 03 00 00 00] = 设置位置目标1000(10.00mm)
[00 00 10 01 00 00 00 00] = 设置电机命令为启动
[00 0B 1E 64 00 00 00 00] = 设置速度目标100mm/min
```

### CANopen NMT状态管理

**NMT (Network Management)** 是CANopen协议中的网络状态管理机制。

#### NMT状态说明
| 状态 | 数值 | 描述 | 功能 |
|------|------|------|------|
| Pre-operational | 0x7F | 预操作状态 | 只能SDO通信，不能实时控制 |
| Operational | 0x05 | 操作状态 | 全功能，支持SDO+PDO通信 |
| Stopped | 0x04 | 停止状态 | 设备停止工作 |

#### NMT命令格式
```
CAN ID: 0x000 (固定NMT命令ID)
数据长度: 2字节
数据格式: [NMT命令, 节点ID]

常用NMT命令:
0x01: Start Remote Node (切换到Operational)
0x02: Stop Remote Node (切换到Stopped)
0x80: Enter Pre-operational (切换到Pre-operational)
0x81: Reset Node (重置节点)
0x82: Reset Communication (重置通信)
```

#### 节点ID=1的NMT命令示例
```
0x000: [01 01] = 启动节点1 (Pre-operational → Operational)
0x000: [02 01] = 停止节点1 (Operational → Stopped)
0x000: [80 01] = 节点1进入预操作 (Operational → Pre-operational)
0x000: [81 01] = 重置节点1
0x000: [82 01] = 重置节点1通信
```

⚠️ **重要**: 电机只有在Operational状态下才能进行实时运动控制！

### CiA 402状态位定义
| 位 | 名称 | 描述 |
|----|------|------|
| bit 0 | Ready to switch on | 准备切换 |
| bit 1 | Switched on | 已切换 |
| bit 2 | Operation enabled | 操作使能 |
| bit 3 | Fault | 故障 |
| bit 4 | Voltage enabled | 电压使能 |
| bit 5 | Quick stop | 快速停止 |
| bit 6 | Switch on disabled | 切换禁用 |

### SDO命令格式（CiA 402对象字典）
```
SDO写入格式（8字节）:
Byte 0:   0x23 (写4字节命令)
Byte 1-2: 对象索引 (小端序)
Byte 3:   子索引
Byte 4-7: 数据值 (小端序)

常用对象字典:
0x6060: 操作模式 (1=轮廓位置, 3=轮廓速度, 6=回零)
0x6081: 轮廓速度 (位置模式下的运动速度, 单位: rpm)
0x60FF: 目标速度 (速度模式下的目标速度, 单位: rpm)
0x607A: 目标位置 (通过RPDO1发送, 单位: encoder pulses)

示例SDO消息:
0x601: [23 60 60 00 01 00 00 00] = 设置轮廓位置模式
0x601: [23 60 60 00 03 00 00 00] = 设置轮廓速度模式
0x601: [23 81 60 00 64 00 00 00] = 设置轮廓速度100rpm
0x601: [23 FF 60 00 04 00 00 00] = 设置目标速度4rpm
```

### TPDO1数据格式（8字节）
```
Byte 0-1: Statusword (小端序)
Byte 2-5: Position actual (小端序, 单位: encoder pulses)
Byte 6-7: Velocity actual (小端序, 单位: rpm)
```

---

## 基础测试步骤

### 测试1：通信超时测试

**目标**：验证通信超时机制

**步骤**：
1. **启动MCU**，不发送任何CAN消息
2. **等待6秒**（超过5秒通信超时）
3. **观察结果**：
   ```
   期望状态：
   System_Status = SYS_ERROR (3)
   System_Error = ERROR_COMMUNICATION (0x0001)
   ```

### 测试2：心跳通信测试

**目标**：验证心跳消息能防止通信超时

**步骤**：
1. **启动MCU**
2. **CAN盒通道1定时发送心跳** (模拟驱动器)：
   ```
   通道1发送:
   ID: 0x701
   Data: [00]
   周期: 1秒
   ```
3. **观察结果**：
   ```
   期望状态：
   System_Error 中不应有 ERROR_COMMUNICATION
   CAN1_Statistics.Last_Heartbeat_Time 应该更新
   ```

### 测试3：基本使能测试

**目标**：测试电机使能命令

**步骤**：
1. **CAN盒通道1先发送心跳**防止超时 (模拟驱动器)：
   ```
   通道1发送:
   ID: 0x701
   Data: [00]
   ```

2. **CAN盒通道2发送使能命令** (模拟上位机)：
   ```
   通道2发送:
   ID: 0x416
   Data: [00 00 10 01 00 00 00 00]
   解析: 地址0(MOTOR_COMMAND), CMD_TYPE_U8, 数据=1(CMD_START)
   ```

3. **观察MCU在CAN1总线发送** (通道1应该能监听到)：
   ```
   通道1应该监听到:
   ID: 0x201
   Data: [0F 00 00 00 00 00 00 00]
   解析: Control=0x000F(CTRL_ENABLE_OPERATION), Target=0
   ```

4. **CAN盒通道1模拟驱动器响应**：
   ```
   通道1发送:
   ID: 0x181
   Data: [47 00 00 00 00 00 64 00]
   // Statusword=0x0047 (Operation enabled), Velocity=100rpm
   ```

5. **观察结果**：
   ```
   期望状态：
   System_Status = SYS_RUNNING (2)
   System_Error = 0 (无错误)
   Motor_State = STATE_RUNNING (1)
   Motor_Velocity_Actual = 100
   ```

---

## 完整状态机测试

### 测试序列A：正常启动流程

```bash
# 步骤1: 通道1发送心跳 (模拟驱动器)
通道1 -> 0x701: [00]

# 步骤2: 通道1模拟"Switch on disabled"状态
通道1 -> 0x181: [40 00 00 00 00 00 00 00]
# 期望: System_Status = SYS_STOPPED

# 步骤3: 通道2发送使能命令 (模拟上位机)
通道2 -> 0x416: [00 00 10 01 00 00 00 00]
# MCU应在CAN1发送: 0x201: [0F 00 00 00 00 00 00 00]

# 步骤4: 通道1模拟"Ready to switch on"状态
通道1 -> 0x181: [41 00 00 00 00 00 00 00]
# 期望: System_Status = SYS_STOPPED

# 步骤5: 通道1模拟"Switched on"状态
通道1 -> 0x181: [43 00 00 00 00 00 00 00]
# 期望: System_Status = SYS_READY

# 步骤6: 通道1模拟"Operation enabled"状态
通道1 -> 0x181: [47 00 00 00 00 00 00 00]
# 期望: System_Status = SYS_RUNNING
```

### 测试序列B：位置控制测试

```bash
# 前提: 电机已使能 (参照测试序列A)

# 步骤1: 通道2先设置位置模式 (模拟上位机)
通道2 -> 0x416: [00 01 10 01 00 00 00 00]
# 解析: 地址1(MOTOR_MODE), CMD_TYPE_U8, 数据=1(MODE_POSITION)

# 步骤2: 通道2发送位置命令 (模拟上位机)
通道2 -> 0x416: [00 03 1F E8 03 00 00 00]
# 解析: 地址3(MOTOR_POSITION_TARGET), CMD_TYPE_U32, 数据=1000(0x03E8小端序)
# Position_Target = 1000 = 10.00mm

# 步骤3: 观察MCU在CAN1发送的消息序列
# 3.1 设置操作模式 (SDO写入)
# 通道1应监听到: 0x601: [23 60 60 00 01 00 00 00]
# 解析: SDO写入0x6060(操作模式)=1(轮廓位置模式)

# 3.2 设置轮廓速度 (SDO写入)
# 通道1应监听到: 0x601: [23 81 60 00 XX XX XX XX]
# 解析: SDO写入0x6081(轮廓速度)=计算的RPM值

# 3.3 启动位置运动 (RPDO1)
# 通道1应监听到: 0x201: [1F 00 40 1F 00 00 00 00]
# 解析: Control=0x001F(新设定点), Target=8000 pulses (10mm*800pulses/mm)

# 步骤3: 通道1模拟位置反馈 (模拟驱动器)
通道1 -> 0x181: [47 00 40 1F 00 00 64 00]
# Position = 8000 pulses, Velocity = 100 rpm

# 期望结果:
# Motor_Position_Actual = 1000 (10.00mm)
# Motor_Velocity_Actual = 2667 (100rpm转换为mm/min)
```

### 测试序列C：速度控制测试

```bash
# 步骤1: 上位机设置速度模式
上位机 -> 0x416: [00 01 10 02 00 00 00 00]
# 解析: 地址1(MOTOR_MODE), CMD_TYPE_U8, 数据=2(MODE_VELOCITY)

# 步骤2: 上位机发送速度命令  
上位机 -> 0x416: [00 0B 1E 64 00 00 00 00]
# 解析: 地址11(MOTOR_VELOCITY_TARGET), CMD_TYPE_U16, 数据=100(小端序)
# Velocity_Target = 100 mm/min

# 步骤3: 观察MCU在CAN1发送的消息序列
# 3.1 设置操作模式 (SDO写入)
通道1应监听到: 0x601: [23 60 60 00 03 00 00 00]
# 解析: SDO写入0x6060(操作模式)=3(轮廓速度模式)

# 3.2 设置目标速度 (SDO写入)
通道1应监听到: 0x601: [23 FF 60 00 04 00 00 00]
# 解析: SDO写入0x60FF(目标速度)=4rpm (100mm/min转换结果)

# 步骤4: CAN盒模拟速度反馈 (模拟驱动器)
通道1发送: 0x181: [47 00 00 00 00 00 04 00]
# 解析: Statusword=0x0047(运行中), Position=0, Velocity=4rpm

# 期望结果:
# Motor_Velocity_Actual = 100 (4rpm转换为mm/min)
# System_Status = SYS_RUNNING (2)
# Motor_State = STATE_RUNNING (1)
```

---

## 故障测试

### 故障测试1：电机故障

```bash
# 步骤1: 模拟电机故障
CAN盒 -> 0x181: [08 00 00 00 00 00 00 00]
# Statusword = 0x0008 (Fault bit set)

# 期望结果:
# System_Status = SYS_ERROR (3)
# System_Error |= ERROR_MOTOR_FAULT (0x0002)
# Motor_State = STATE_ERROR (4)
```

### 故障测试2：紧急报文

```bash
# 步骤1: 发送紧急报文
CAN盒 -> 0x081: [00 10 02 00 00 00 00 00]
# Error Code = 0x1000, Error Register = 0x02

# 期望结果:
# System_Status = SYS_ERROR (3)
# System_Error |= ERROR_MOTOR_FAULT (0x0002)
```

### 故障测试3：SDO错误响应

```bash
# 前提: MCU发送了SDO命令

# 步骤1: CAN盒发送SDO错误响应
CAN盒 -> 0x581: [80 60 60 00 00 00 20 06]
# Abort Code = 0x06200000 (Object does not exist)

# 期望结果:
# System_Error |= ERROR_COMMUNICATION (0x0001)
# CAN1_Statistics.sdo_write_error++
```

---

## 性能测试

### 延迟测试

**目标**：测量从上位机命令到CAN1输出的延迟

**步骤**：
1. **记录时间戳T1**：上位机发送CAN2消息
2. **记录时间戳T2**：CAN盒收到CAN1消息
3. **计算延迟**：T2 - T1
4. **期望延迟**：< 10ms（主循环周期影响）

### 吞吐量测试

**目标**：测试连续命令处理能力

**步骤**：
1. **连续发送命令**：间隔50ms
2. **观察统计信息**：
   - `CAN1_Statistics.commands_sent`
   - `CAN1_Statistics.command_changes`
3. **验证无丢失**：所有命令都应被处理

---

## 调试技巧

### 实时监控变量

在Keil中添加以下变量到Watch窗口：
```c
Protocol_Data                    // 核心数据结构
Change_Flags.byte               // 事件标志字节
CAN1_Statistics                 // CAN1统计信息
CAN_RxBuffer                    // CAN2接收缓冲区
```

### 时间戳调试

```c
// 在关键函数中添加时间戳
uint32_t timestamp = HAL_GetTick();
// 用于分析时序问题
```

### 消息计数器

监控以下计数器验证消息流：
- `CAN1_Statistics.messages_sent`
- `CAN1_Statistics.messages_received`
- `System_Statistics.Message_Process_Count`

### CAN过滤器检查

确认CAN1接收过滤器设置：
```c
// 检查是否接收以下ID范围：
// 0x181 (TPDO1)
// 0x581 (SDO响应)  
// 0x081 (紧急报文)
// 0x701 (心跳)
```

---

## 常见问题

### Q1: MCU发送命令后System_Error=0x01
**原因**：5秒内未收到驱动器心跳或状态反馈  
**解决**：CAN盒发送心跳消息 `0x701: [00]`

### Q2: System_Status一直是SYS_ERROR
**原因**：状态位解析错误或故障位误判  
**解决**：检查TPDO1的Statusword字段

### Q3: CAN1收不到消息
**原因**：
- CAN过滤器配置错误
- 节点ID不匹配  
- CAN波特率不匹配

**解决**：
1. 检查节点ID设置 (默认为1)
2. 确认波特率 500Kbps
3. 检查硬件连接和终端电阻

### Q4: 位置/速度数值异常
**原因**：单位转换错误  
**解决**：
- 位置: encoder_pulses ↔ mm*100 (比例系数800)
- 速度: rpm ↔ mm/min (比例系数26.67)

### Q6: SDO命令返回错误0x06070013
**原因**：控制字6040h使用了错误的数据长度格式
**解决**：控制字必须使用2字节格式(2B)，不能用1字节格式(2F)
- ❌ 错误: `2F 40 60 00 0F 00 00 00`  
- ✅ 正确: `2B 40 60 00 0F 00 00 00`

### Q7: CiA402状态机跳步骤导致Switch On Disabled  
**原因**：直接发送Enable Operation命令，跳过了Shutdown和Switch On步骤
**解决**：必须严格按CiA402状态机顺序执行：
1. `2B 40 60 00 06 00 00 00` (Shutdown)
2. `2B 40 60 00 07 00 00 00` (Switch On)  
3. `2B 40 60 00 0F 00 00 00` (Enable Operation)
4. `2B 40 60 00 1F 00 00 00` (Start Motion)

### Q8: 电机不运动但状态正常
**原因**：设备处于Pre-operational状态，只能配置参数，不能实时控制
**解决**：发送NMT命令切换到Operational状态
- 命令：`0x000: [01 01]` (Start Remote Node)
- 确认CiA301 NMT state变为Operational (0x05)
- 只有Operational状态下电机才能真正运动

### Q9: NMT状态查看和控制
**查看当前状态**：在CANopen工具中查找"CiA301 NMT state"显示
**状态含义**：
- Pre-operational (0x7F): 配置状态，不能运动
- Operational (0x05): 运行状态，可以运动控制
- Stopped (0x04): 停止状态

### Q5: 事件标志不触发
**原因**：CAN2未正确调用事件标志设置函数  
**解决**：检查 `CAN2_Set_Protocol_Change_Flag()` 调用

---

## 🚀 完整电机控制测试 (高速度5000rpm)

**测试目标**: 验证电机高速运行和正确的加速度控制

**命令序列**:
```bash
# 0. NMT状态管理 - 切换到Operational状态
通道1发送: 0x000: [01 01]  # Start Remote Node (Pre-operational → Operational)

# 1. CiA402状态机初始化 (严格按序列)
通道1发送: 0x601: [2B 40 60 00 06 00 00 00]  # Shutdown
通道1发送: 0x601: [2B 40 60 00 07 00 00 00]  # Switch On
通道1发送: 0x601: [2B 40 60 00 0F 00 00 00]  # Enable Operation

# 2. 设置运动参数
通道1发送: 0x601: [2F 60 60 00 03 00 00 00]  # 速度模式
通道1发送: 0x601: [23 83 60 00 E8 03 00 00]  # 加速度1000 rad/s²
通道1发送: 0x601: [23 84 60 00 E8 03 00 00]  # 减速度1000 rad/s²
通道1发送: 0x601: [23 FF 60 00 88 13 00 00]  # 目标速度5000rpm

# 3. 启动运动
通道1发送: 0x601: [2B 40 60 00 1F 00 00 00]  # 启动 (Controlword = 0x1F)

# 4. 模拟驱动器响应
通道1接收: 0x581: [60 40 60 00 00 00 00 00]  # SDO写入成功确认
通道1接收: 0x181: [47 00 XX XX XX XX 88 13]  # 状态反馈，速度5000rpm
```

**期望结果**:
- CiA301 NMT state = Operational (0x05)
- System_Status = SYS_RUNNING (2)
- Motor_State = STATE_RUNNING (1) 
- Motor_Velocity_Actual = 5000rpm 对应的mm/min值
- 无任何错误标志

---

## 测试报告模板

### 基本信息
- 测试日期：____
- 测试人员：____
- 固件版本：____
- CAN盒型号：____

### 测试结果
| 测试项目 | 期望结果 | 实际结果 | 状态 |
|----------|----------|----------|------|
| 通信超时测试 | SYS_ERROR | ____ | □通过 □失败 |
| 心跳通信测试 | 无通信错误 | ____ | □通过 □失败 |
| 基本使能测试 | SYS_RUNNING | ____ | □通过 □失败 |
| 位置控制测试 | 正确位置反馈 | ____ | □通过 □失败 |
| 速度控制测试 | 正确速度反馈 | ____ | □通过 □失败 |
| 故障处理测试 | SYS_ERROR | ____ | □通过 □失败 |

### 性能指标
- 命令响应延迟：____ms
- 连续命令处理能力：____次/秒
- 内存使用情况：正常 □ / 异常 □

### 问题记录
1. ________________
2. ________________
3. ________________

---

**测试完成后，请根据结果分析系统性能，并针对发现的问题制定改进方案。**