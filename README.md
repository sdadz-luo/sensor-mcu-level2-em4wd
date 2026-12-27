# 电磁循迹四驱小车

测控二级项目（传感器与单片机应用综合实践）的电磁循迹四驱小车固件工程：以 STM32H750VBT6 核心板为主控，通过 4 路电磁线圈感知赛道导线、TB6612 驱动 4 台带编码器的电机，在 PVC 赛道（含圆环、坡道、直角弯）上自主循迹。同仓库另有配套遥控器固件工程 `remote-controller/`（STM32F103C8T6 + NRF24L01P-R + 0.96 寸 I2C OLED + 双摇杆与 12 键），用于手动遥控与模式切换。

## 当前状态

车端固件与遥控器固件均已实现并编译通过（车端 2026-12-27 0 Error / 0 Warning，遥控器 2026-12-26 0 Error / 0 Warning），核心板桌面驱动实测（含 ToF、NRF24 模块单测）与遥控器板交互验证通过；实车标定整定、新板（方案 A）打板与整机联调待做。实现范围、构建体积与待确认项见 `CLAUDE.md` 第三节与第九节。

## 文档索引

| 文档 | 内容 |
| --- | --- |
| `docs/二级项目整体方案规划.md` | 总体方案（权威）：选型、电气预算、引脚定义、控制策略与参数表、软件架构、实施计划 |
| `docs/电磁检测方案.md` | 电磁检测与线圈：原理、线圈制作与安装（方案 C）、系统扫描验收 |
| `docs/调理板设计方案.md` | 电磁调理（OPM4A V3.3 模块）：电路参数、电源、H17 接口、调试验收 |
| `docs/主板设计方案.md` | 主板画板规范：引脚总表、电源树、模块接口、评审清单 |
| `docs/软件配置方案.md` | 逐外设 CubeMX 配置参数、生成验证步骤、硬件到货实测方法 |
| `docs/遥控器方案.md` | 遥控器工程：硬件/CubeMX 配置、摇杆映射与多层菜单、无线参数、上下行协议与车端配合 |
| `docs/任务书缺口清单.md` | 24 级任务书要求缺口及补齐方向 |
| `CLAUDE.md` | AI 协作速查：文档地图、引脚、模块速查、工程约束与陷阱 |
| `task_plan.md` / `findings.md` / `progress.md` | 跨会话计划与下一步、调研结论、阶段进度 |

## 目录结构

```text
CLAUDE.md / README.md                      # AI 速查 / 工程入口
docs/                                      # 项目文档与 PCB 工程（见文档索引）
four-wheel-drive_electromagnetic_car/      # 车端 CubeMX 工程（Core 生成代码 / code 用户模块 / Drivers / MDK-ARM）
remote-controller/                         # 遥控器 CubeMX 工程（STM32F103C8T6，结构同上；tools/gen_font.py 生成 OLED 字库）
龙哥开源/                                  # 课程参考实现（gitignore）
```

## 快速开始

环境：Keil MDK 5.33+（装 STM32H7xx_DFP 与 STM32F1xx_DFP）、STM32CubeMX 6.17（改外设时用）、DAP-Link（SWD 烧录）、VS Code + clangd（工程根 `.clangd` 已生成）。

1. 打开 `four-wheel-drive_electromagnetic_car/MDK-ARM/four-wheel-drive_electromagnetic_car.uvprojx`，Build 编译，输出 `.hex` 到 `MDK-ARM/four-wheel-drive_electromagnetic_car/`（命令行构建命令与退出码判读见 `CLAUDE.md` 第五节）；
2. 烧录：XTARK 无线 DAP 直插核心板板载 8 针烧录口（SWD + 串口透传）；上电后屏显示启动页并进入参数菜单；
3. 遥控器：打开 `remote-controller/MDK-ARM/remote-controller.uvprojx` 编译，经板载 H1 4 针 SWD 口烧录（CMSIS-DAP 时钟设 1 MHz）；
4. 调试波形：USART1（115200 8N1，经无线 DAP 虚拟串口）接 VOFA+ JustFloat，8 通道、Δt=10 ms，通道定义见 `CLAUDE.md` 第七节。

修改外设时用 STM32CubeMX 6.17 打开 `.ioc` 并 GENERATE CODE，之后回 Keil 复查 MicroLIB、调试器与优化等级（会被重置）。

## 实施顺序

按 `docs/二级项目整体方案规划.md` 第 7 节推进：

1. **P1 组装与点亮**：采购、车体装配、工程编译下载，4 个轮子独立正反转可控；
2. **P2 闭环驱动**：编码器测速、速度环，阶跃响应无超调且稳态误差 < 5%；
3. **P3 电磁传感**：线圈制作/谐振调谐、OPM4A 调理模块接入、ADC 标定，4 通道幅值随横向位置单调变化；
4. **P4 循迹闭环**：转向环、差速分配、直角弯/圆环识别，直道不脱线、直角弯不冲出；
5. **P5 全赛道调优**：坡道处理、全程联调，全赛道连续 3 圈无人工干预。

装车后按 `docs/软件配置方案.md` 第 6 节逐项实测，并完成方向表（`motor.c`/`encoder.c`）、左右归属表（`ctrl.c`）、线圈通道接线（方案 C 安装见 `docs/电磁检测方案.md` 3.4 节与 `docs/图片/线圈安装图.svg`）与速度/转向增益整定；装车前的硬件红线（编码器 3.3V 供电、ToF 5V 域电平转换、TF 卡座禁用等）见 `CLAUDE.md` 第六节与第八节。
