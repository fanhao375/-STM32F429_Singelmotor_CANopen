# Technosoft iPOS 驱动器资料总结

## 1. 驱动器概述

### 1.1 产品信息
- **厂商**: Technosoft SA
- **产品系列**: iPOS (intelligent Position Controller)
- **类型**: 智能型CANopen伺服驱动器
- **特点**: 集成运动控制器和驱动器于一体

### 1.2 核心技术规格
- **CANopen协议**: 完全兼容CiA 301 v4.2和CiA 402 v4.0标准
- **内置控制器**: 32位DSP处理器
- **编程语言**: TML (Technosoft Motion Language)
- **通信接口**: CANopen, RS232, 数字I/O
- **反馈系统**: 支持编码器、解析器、Hall传感器

### 1.3 系统架构
```
上位机 → CANopen网络 → iPOS驱动器 → 伺服电机 + 编码器
                     ↓
                   内置TML程序
                   运动控制逻辑
```

## 2. CANopen功能特性

### 2.1 支持的CANopen服务
- **SDO (Service Data Object)**: 参数配置和读取
- **PDO (Process Data Object)**: 实时数据交换
- **NMT (Network Management)**: 节点状态管理
- **SYNC**: 同步控制
- **EMCY**: 紧急报文
- **心跳监控**: 节点活跃性检测

### 2.2 网络配置
- **节点ID**: 1-127可配置
- **波特率**: 10kbps - 1Mbps
- **LSS协议**: 支持自动节点配置
- **多网络**: 支持多个CANopen网络

## 3. CiA 402设备轮廓

### 3.1 状态机
iPOS完全实现CiA 402状态机，包含以下状态：
- **Not Ready to Switch On** (初始状态)
- **Switch On Disabled** (开关禁止)
- **Ready to Switch On** (准备开关接通)
- **Switched On** (已开关接通)
- **Operation Enabled** (操作使能)
- **Quick Stop Active** (快速停止激活)
- **Fault Reaction Active** (故障反应激活)
- **Fault** (故障状态)

### 3.2 控制字和状态字
```c
// 控制字 (6040h) - 发送给驱动器
#define CTRL_SWITCH_ON          (1 << 0)    // 开关接通
#define CTRL_ENABLE_VOLTAGE     (1 << 1)    // 使能电压
#define CTRL_QUICK_STOP         (1 << 2)    // 快速停止
#define CTRL_ENABLE_OPERATION   (1 << 3)    // 使能操作
#define CTRL_NEW_SET_POINT      (1 << 4)    // 新设定点
#define CTRL_CHANGE_SET_IMM     (1 << 5)    // 立即改变设定点
#define CTRL_ABS_REL            (1 << 6)    // 绝对/相对
#define CTRL_FAULT_RESET        (1 << 7)    // 故障复位
#define CTRL_HALT               (1 << 8)    // 停止

// 状态字 (6041h) - 从驱动器读取
#define STAT_READY_SWITCH_ON    (1 << 0)    // 准备开关接通
#define STAT_SWITCHED_ON        (1 << 1)    // 已开关接通
#define STAT_OPERATION_ENABLED  (1 << 2)    // 操作使能
#define STAT_FAULT              (1 << 3)    // 故障
#define STAT_VOLTAGE_ENABLED    (1 << 4)    // 电压使能
#define STAT_QUICK_STOP         (1 << 5)    // 快速停止
#define STAT_SWITCH_ON_DISABLED (1 << 6)    // 开关接通禁止
#define STAT_WARNING            (1 << 7)    // 警告
#define STAT_TARGET_REACHED     (1 << 10)   // 目标到达
#define STAT_INTERNAL_LIMIT     (1 << 11)   // 内部限制激活
```

## 4. 操作模式

### 4.1 标准操作模式 (6060h)
| 模式值 | 模式名称 | 说明 | 适用场景 |
|--------|----------|------|----------|
| 1 | pp (Profile Position) | 轮廓位置模式 | 点到点定位 |
| 3 | pv (Profile Velocity) | 轮廓速度模式 | 连续运行 |
| 4 | tq (Torque Profile) | 扭矩轮廓模式 | 力控制 |
| 6 | hm (Homing) | 回零模式 | 建立坐标系 |
| -1 | csp (Cyclic Synchronous Position) | 循环同步位置 | 实时位置控制 |
| -2 | csv (Cyclic Synchronous Velocity) | 循环同步速度 | 实时速度控制 |
| -3 | cst (Cyclic Synchronous Torque) | 循环同步扭矩 | 实时力控制 |

### 4.2 回零方法 (6098h)
```c
// 常用回零方法
#define HOME_NEG_LIMIT_SWITCH      1    // 负限位开关
#define HOME_POS_LIMIT_SWITCH      2    // 正限位开关  
#define HOME_POS_HOME_SWITCH       7    // 正向原点开关
#define HOME_NEG_HOME_SWITCH       11   // 负向原点开关
#define HOME_CURRENT_POSITION      35   // 当前位置设为原点
```

## 5. 重要CANopen对象字典

### 5.1 基本控制对象
| 索引 | 子索引 | 对象名称 | 数据类型 | 访问 | 说明 |
|------|--------|----------|----------|------|------|
| 6040h | 0 | Controlword | UNSIGNED16 | RW | 控制字 |
| 6041h | 0 | Statusword | UNSIGNED16 | RO | 状态字 |
| 6060h | 0 | Modes of Operation | INTEGER8 | RW | 操作模式 |
| 6061h | 0 | Modes of Operation Display | INTEGER8 | RO | 当前操作模式 |

### 5.2 位置相关对象
| 索引 | 子索引 | 对象名称 | 数据类型 | 访问 | 说明 |
|------|--------|----------|----------|------|------|
| 6062h | 0 | Position Demand Value | INTEGER32 | RO | 位置指令值 |
| 6063h | 0 | Position Actual Internal Value | INTEGER32 | RO | 内部实际位置 |
| 6064h | 0 | Position Actual Value | INTEGER32 | RO | 实际位置值 |
| 6067h | 0 | Position Window | UNSIGNED32 | RW | 位置窗口 |
| 6068h | 0 | Position Window Time | UNSIGNED16 | RW | 位置窗口时间 |
| 607Ah | 0 | Target Position | INTEGER32 | RW | 目标位置 |
| 607Dh | 1 | Software Position Limit Min | INTEGER32 | RW | 软件位置限制最小值 |
| 607Dh | 2 | Software Position Limit Max | INTEGER32 | RW | 软件位置限制最大值 |

### 5.3 速度相关对象  
| 索引 | 子索引 | 对象名称 | 数据类型 | 访问 | 说明 |
|------|--------|----------|----------|------|------|
| 606Bh | 0 | Velocity Demand Value | INTEGER32 | RO | 速度指令值 |
| 606Ch | 0 | Velocity Actual Value | INTEGER32 | RO | 实际速度值 |
| 606Dh | 0 | Velocity Window | UNSIGNED16 | RW | 速度窗口 |
| 606Eh | 0 | Velocity Window Time | UNSIGNED16 | RW | 速度窗口时间 |
| 606Fh | 0 | Velocity Threshold | UNSIGNED16 | RW | 速度阈值 |
| 6070h | 0 | Velocity Threshold Time | UNSIGNED16 | RW | 速度阈值时间 |
| 60FFh | 0 | Target Velocity | INTEGER32 | RW | 目标速度 |

### 5.4 扭矩相关对象
| 索引 | 子索引 | 对象名称 | 数据类型 | 访问 | 说明 |
|------|--------|----------|----------|------|------|
| 6071h | 0 | Target Torque | INTEGER16 | RW | 目标扭矩 |
| 6074h | 0 | Torque Demand Value | INTEGER16 | RO | 扭矩指令值 |
| 6077h | 0 | Torque Actual Value | INTEGER16 | RO | 实际扭矩值 |
| 6078h | 0 | Current Actual Value | INTEGER16 | RO | 实际电流值 |

### 5.5 轮廓参数对象
| 索引 | 子索引 | 对象名称 | 数据类型 | 访问 | 说明 |
|------|--------|----------|----------|------|------|
| 6081h | 0 | Profile Velocity | UNSIGNED32 | RW | 轮廓速度 |
| 6082h | 0 | End Velocity | UNSIGNED32 | RW | 结束速度 |
| 6083h | 0 | Profile Acceleration | UNSIGNED32 | RW | 轮廓加速度 |
| 6084h | 0 | Profile Deceleration | UNSIGNED32 | RW | 轮廓减速度 |
| 6085h | 0 | Quick Stop Deceleration | UNSIGNED32 | RW | 快速停止减速度 |

### 5.6 回零相关对象
| 索引 | 子索引 | 对象名称 | 数据类型 | 访问 | 说明 |
|------|--------|----------|----------|------|------|
| 6098h | 0 | Homing Method | INTEGER8 | RW | 回零方法 |
| 6099h | 1 | Homing Speeds - Speed 1 | UNSIGNED32 | RW | 回零速度1(快速) |
| 6099h | 2 | Homing Speeds - Speed 2 | UNSIGNED32 | RW | 回零速度2(慢速) |
| 609Ah | 0 | Homing Acceleration | UNSIGNED32 | RW | 回零加速度 |

### 5.7 限制和监控对象
| 索引 | 子索引 | 对象名称 | 数据类型 | 访问 | 说明 |
|------|--------|----------|----------|------|------|
| 6080h | 0 | Max Motor Speed | UNSIGNED32 | RW | 电机最大速度 |
| 6073h | 0 | Max Current | UNSIGNED16 | RW | 最大电流 |
| 6075h | 0 | Motor Rated Current | UNSIGNED32 | RW | 电机额定电流 |
| 6076h | 0 | Motor Rated Torque | UNSIGNED32 | RW | 电机额定扭矩 |

## 6. TML (Technosoft Motion Language)

### 6.1 TML概述
TML是Technosoft专有的运动控制编程语言，具有以下特点：
- **实时执行**: 在驱动器内部实时运行
- **事件驱动**: 支持中断和事件处理
- **丰富指令集**: 包含运动控制、I/O操作、数学运算等
- **调试支持**: 支持在线调试和监控

### 6.2 TML主要功能
```c
// 运动控制指令示例
PSET = 10000;           // 设置目标位置
SAP;                    // 开始绝对位置运动
WAIT(MST, b1);          // 等待运动完成

// I/O操作
SOUT1 = 1;              // 设置数字输出1
if (SIN1 == 1) {        // 检查数字输入1
    // 执行某些操作
}

// 数学运算
temp = APOS * 2;        // 当前位置乘以2
PSET = temp + 1000;     // 设置新的目标位置
```

### 6.3 TML变量类型
- **运动变量**: APOS(实际位置), ASPD(实际速度), PSET(位置设定)等
- **I/O变量**: SIN1-8(数字输入), SOUT1-8(数字输出)等  
- **系统变量**: SRL(状态寄存器), UMC(微步计数器)等
- **用户变量**: 自定义整型和浮点型变量

## 7. PDO映射配置

### 7.1 TPDO1 (传输PDO1) - 默认映射
```c
// 驱动器 → 主站 (状态反馈)
Byte 0-1: 状态字 (6041h)
Byte 2-5: 实际位置 (6064h) 
Byte 6-7: 实际速度的低16位 (606Ch)
```

### 7.2 RPDO1 (接收PDO1) - 默认映射  
```c
// 主站 → 驱动器 (控制指令)
Byte 0-1: 控制字 (6040h)
Byte 2-5: 目标位置 (607Ah)
Byte 6-7: 保留
```

### 7.3 动态PDO映射
iPOS支持动态重新配置PDO映射，可以根据应用需求自定义数据交换内容。

## 8. 错误处理和诊断

### 8.1 错误代码 (603Fh)
```c
// 标准CANopen错误代码
#define ERROR_GENERIC               0x1000  // 通用错误
#define ERROR_CURRENT_INPUT         0x2310  // 电流输入错误
#define ERROR_VOLTAGE_INPUT         0x3210  // 电压输入错误
#define ERROR_TEMPERATURE           0x4210  // 温度错误
#define ERROR_COMMUNICATION         0x5000  // 通信错误
#define ERROR_DEVICE_PROFILE        0x6010  // 设备配置错误
#define ERROR_FOLLOWING_ERROR       0x8611  // 跟踪误差
#define ERROR_POSITION_LIMIT        0x8612  // 位置限制错误
```

### 8.2 诊断功能
- **在线监控**: 通过CANopen或RS232实时监控参数
- **事件记录**: 记录关键事件和错误历史
- **参数验证**: 自动验证参数设置的合理性
- **性能分析**: 提供运动性能分析工具

## 9. 配置和调试工具

### 9.1 EasySetUp
Technosoft提供的图形化配置工具：
- **参数配置**: 可视化设置所有驱动器参数
- **调试功能**: 实时监控和调试
- **TML开发**: TML程序编写和下载
- **示波器功能**: 实时波形显示

### 9.2 EasyMotion Studio
高级运动控制开发环境：
- **项目管理**: 完整的项目开发流程
- **仿真功能**: 运动仿真和验证
- **代码生成**: 自动生成初始化代码
- **文档生成**: 自动生成技术文档

## 10. 应用示例

### 10.1 基本位置控制流程
```c
// 1. 初始化驱动器
// 通过SDO设置基本参数

// 2. 启动状态机
控制字 = 0x0006;  // 关闭电压
控制字 = 0x0007;  // 切换接通  
控制字 = 0x000F;  // 使能操作

// 3. 设置位置模式
操作模式 (6060h) = 1;  // pp模式

// 4. 运动控制
目标位置 (607Ah) = 10000;
轮廓速度 (6081h) = 1000; 
控制字 = 0x001F;  // 启动运动

// 5. 等待完成
while(!(状态字 & (1<<10))) {
    // 等待目标到达位
}
```

### 10.2 多轴同步控制
利用SYNC对象可实现多个iPOS驱动器的同步运动控制。

## 11. 技术优势

### 11.1 集成度高
- 驱动器 + 控制器 + 编程环境一体化
- 减少系统复杂度和布线

### 11.2 实时性能优秀
- 内置DSP处理器确保实时响应
- TML程序本地执行，响应速度快

### 11.3 编程灵活性强
- TML语言功能丰富
- 支持复杂运动逻辑和算法

### 11.4 标准化程度高
- 完全兼容CANopen标准
- 易于集成到现有系统

### 11.5 调试和维护便利
- 丰富的开发工具支持
- 完善的诊断和监控功能

## 12. 典型应用场景

- **包装机械**: 高速精确定位
- **印刷设备**: 多轴同步控制  
- **纺织机械**: 张力控制和位置控制
- **医疗设备**: 精密运动控制
- **机器人系统**: 多关节协调控制
- **自动化生产线**: 传送带和分拣系统

本文档基于Technosoft iPOS CANopen编程手册整理，为系统集成和开发提供全面的技术参考。