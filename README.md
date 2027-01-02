# 电磁循迹四驱小车（测控二级项目）

> **项目已停止开发。** 车端速度和转向增益默认为 0，固件未经实车验证，不能直接用于自主循迹。

基于 STM32H750VBT6 的四驱电磁循迹小车固件：用 4 路电磁线圈感知赛道导线位置，经 TB6612 驱动 4 台带编码器的电机，设计目标是在含圆环、直角弯等元素的 PVC 赛道上自主循迹。同仓库附带配套遥控器固件（STM32F103C8T6），用于手动遥控、模式切换与遥测显示。

车端与遥控器的首版固件均已通过 Keil 编译（0 Error / 0 Warning），核心板桌面测试和传感器单模块测试已通过。主板尚未打板，实车标定与整机联调均未完成。

## 系统组成

车端（`four-wheel-drive_electromagnetic_car/`）：

| 部件 | 型号 / 规格 | 说明 |
| --- | --- | --- |
| 主控 | STM32H750VBT6 核心板（480 MHz，128 KB Flash / 1 MB RAM） | CubeMX + HAL，Keil MDK 工程 |
| 电机 ×4 | MG310P20（1:20.409，GMR 500 线编码器，65 mm 轮） | 3S 供电，编码器 3.3 V 供电 |
| 驱动 | TB6612FNG ×2（四路，PWM 16 kHz） | 每电机 1 路 PWM + 2 路方向 GPIO |
| 电磁检测 | 4 路线圈 + 逐飞 OPM4A V3.3 调理板 | 方案 C：中间左右向一对循迹、外侧前后向一对做元素检测（见 `docs/电磁检测方案.md`） |
| 姿态 | IMU963RA（SPI2） | 陀螺 z 轴用于转向阻尼与圆环累计转角 |
| 无线 | NRF24L01+（SPI3） | 2.4 GHz，接收遥控指令并回传遥测 |
| 测距 | VL53L3CX ToF（I2C2） | 定距跟随与显示 |
| 人机 | IPS200PRO 2.0 寸屏 + 五向按键 | 参数菜单、模式选择、演示页 |
| 调试 | USART1（115200 8N1） | VOFA+ JustFloat 波形，8 通道 100 Hz |

遥控器（`remote-controller/`）：STM32F103C8T6 + NRF24L01P-R + 0.96 寸 I2C OLED + 双摇杆 + 12 键。

## 主要功能

- **速度闭环**：5 ms 周期，四轮增量式 PID，目标与反馈均为真实速度（m/s），三档物理加速度斜坡。
- **电磁循迹**：10 ms 周期，四通道 5 轮去极值平均，差比和 `err` 与元素特征解算；双 PD 转向（误差 PD + 陀螺阻尼 PD）。
- **元素状态机**：直道 / 弯道 / 圆环（双口确认 + 里程窗 + 陀螺转角，仅入环阶段电感加权）；直角弯不特殊处理，由双 PD 通过；四路无信号连续 500 ms 停车。
- **运行模式**：IDLE / TRACK（循迹）/ REMOTE（遥控）/ HOLD（ToF 定距跟随）；TRACK 下关屏且不接受遥控命令。
- **菜单与参数**：屏幕阻塞菜单调速度与转向增益，Flash 末尾 16 KB 追加日志持久化。
- **遥控器**：摇杆混控、速度上限与急停、模式请求、OLED 运行页（显示模式/速度/ToF，遥测经 NRF24 ACK payload 回传）。

实车标定与功能缺口见[停止开发时的未完成项](#停止开发时的未完成项)。

## 目录结构

```text
docs/                                      # 方案文档与 PCB 工程（见"文档"）
four-wheel-drive_electromagnetic_car/      # 车端 CubeMX 工程：Core/ 生成代码、code/ 用户模块、Drivers/ HAL、MDK-ARM/ Keil 工程
remote-controller/                         # 遥控器 CubeMX 工程（结构同上；tools/gen_font.py 生成 OLED 字库）
AGENTS.md                                  # 面向 AI 协作者的速查：引脚、模块接口、工程约束与陷阱
task_plan.md / findings.md / progress.md   # 跨会话计划、调研结论与阶段进度
```

## 快速开始

### 环境

- Keil MDK 5.33+（安装 STM32H7xx_DFP 与 STM32F1xx_DFP）
- STM32CubeMX 6.17（仅在修改外设配置时需要）
- DAP-Link 调试器（SWD）
- VOFA+（可选，看调试波形）

### 构建

在仓库根目录执行（`UV4.exe` 位于 Keil 安装目录，如 `D:/keil5/UV4/UV4.exe`，必要时写完整路径）：

```bash
UV4.exe -b "four-wheel-drive_electromagnetic_car/MDK-ARM/four-wheel-drive_electromagnetic_car.uvprojx" -j0 -o "keil_build.log"
```

遥控器工程：

```bash
UV4.exe -b "remote-controller/MDK-ARM/remote-controller.uvprojx" -j0 -o "keil_build_remote.log"
```

预期结果：退出码 0（无错无警）；日志末尾为 `0 Error(s), 0 Warning(s)`。退出码 1 表示仅有警告，2 表示有错误。产物 `.hex` 在各自 `MDK-ARM/<工程名>/` 下。

也可用 Keil 图形界面直接打开 `.uvprojx` 编译。

### 烧录

- 车端：DAP-Link SWD 经核心板 8 针烧录口（XTARK 无线 DAP 可直插）。
- 遥控器：经板载 H1 4 针 SWD 口，CMSIS-DAP 时钟设 **1 MHz**（10 MHz 读回非法 IDCODE）。

### 运行与调试

1. 车端上电后显示启动页并进入参数菜单，用五向按键选"开始运行"发车（发车前有 1 s 延时）。
2. 调试波形：USART1（115200 8N1，经烧录口透传）接 VOFA+ 的 JustFloat 协议，8 通道、每 100 ms 一帧，通道定义见 `AGENTS.md` 第七节。
3. 修改外设配置：用 STM32CubeMX 6.17 打开 `.ioc` 并 GENERATE CODE，之后在 Keil 复查 MicroLIB、调试器、优化等级与 scatter 配置（会被 CubeMX 重置）。

## 文档

| 文档 | 内容 |
| --- | --- |
| `docs/二级项目整体方案规划.md` | 总体方案：选型、电气预算、引脚定义、控制策略与参数表、软件架构、实施计划 |
| `docs/电磁检测方案.md` | 电磁检测原理、线圈制作安装（方案 C）、系统扫描验收 |
| `docs/调理板设计方案.md` | OPM4A V3.3 调理模块：电路参数、电源、H17 接口、逐级调试 |
| `docs/主板设计方案.md` | 主板画板规范：引脚总表、电源树、模块接口、评审清单 |
| `docs/软件配置方案.md` | CubeMX 逐外设配置参数、生成后检查、硬件实测方法（第 6 节） |
| `docs/遥控器方案.md` | 遥控器硬件、摇杆映射、多层菜单、无线参数与 32 字节上下行帧格式 |
| `docs/任务书缺口清单.md` | 任务书要求与当前实现的缺口及补齐方向 |
| `AGENTS.md` | 引脚表、模块速查、跨模块约定、H7 工程陷阱 |

## 停止开发时的未完成项

- **实车标定**：方向表（`motor.c` / `encoder.c`）、左右归属（`ctrl.c`）、线圈通道与朝向、速度/转向增益、元素阈值与幅值门限、ToF 固定偏移固化。
- **主板与整机**：方案 A 主板打板后复核 ToF/NRF24 接口供电与电平转换；联调 TRACK / REMOTE / HOLD 三模式与遥控器交互。
- **遥控器**：摇杆符号与端点标定、菜单与模式请求实机验证。
- **未实现功能**：坡道识别与处理、自动停车、接近开关驱动。

## 许可证

本项目采用 [MIT 许可证](LICENSE)。
