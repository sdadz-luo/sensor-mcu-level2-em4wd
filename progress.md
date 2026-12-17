# 阶段进度记录

> 每次阶段结束追加「目标 / 已完成 / 剩余」。本文件保留过程历史；项目文档只留当前事实。

## 2026-12-14

- 目标：首次核对 CubeMX 配置与方案 / 已完成：列表确认全部引脚无冲突，列出 12 项待修正项（ADC 扫描与采样、PLL2、SPI 分频、GPIO 上拉/初始电平/速度、TIM2、编码器滤波）/ 剩余：按清单修正
- 目标：确认串口外设 / 已完成：由 LPUART1 改回 USART1（PA9/PA10 AF7，115200 8N1）/ 剩余：其余修正项

## 2026-12-16

- 目标：恢复时钟树并修正首批配置 / 已完成：21:36 生成——PLL1 恢复 480 MHz（VOS0、FLASH_LATENCY_4、AHB/APB 全 /2）、TIM2 删除、GPIO/编码器上拉与速度、CS/RST 初始 High、SPI CS/时钟速度脚设置 / 剩余：SPI 时钟、ADC 采样档位、IC2 滤波、USART1 中断
- 目标：修完 ADC/滤波/中断 / 已完成：22:08 生成并编译——ADC 四 Rank 64.5 cycles、TIM3/4/5/8 IC2Filter=3、USART1 NVIC 启用，Keil 0 Error / 0 Warning / 剩余：SPI 时钟超限（PLL2P 40 MHz ÷2 = 20 MHz > LSM6DSO 10 MHz）
- 目标：SPI 时钟合法化 / 已完成：试 PLL1Q 480 MHz 触发时钟树红色（SPI123 上限 200 MHz）；改用 PLL3 M=5/N=48/P=4 → PLL3P 60 MHz，SPI2 /8=7.5 MHz、SPI3 /2=30 MHz，USART1 优先级改 2；22:34 生成、22:35 编译 0 Error / 0 Warning（Code=44150 B）/ 剩余：文档同步
- 目标：全面同步文档 / 已完成：二级项目整体方案规划 v0.4、软件配置方案 v0.2、主板设计方案 v0.2、CLAUDE.md、README.md、任务书缺口清单 同步 / 剩余：去历史化
- 目标：文档去历史化与长期任务文件落盘 / 已完成：删除软件配置方案第 9 节历史记录及各文档历史措辞；建立三文件（`task_plan.md`、`findings.md`、`progress.md`）/ 剩余：git 提交（待用户确认）、硬件到货实测
- 目标：按用户要求调整目录与命名 / 已完成：三文件移至项目根目录；新建 `docs/`，`方案规划.md` → `docs/二级项目整体方案规划.md`、`底板设计方案.md` → `docs/主板设计方案.md`、`CubeMX配置方案.md` → `docs/软件配置方案.md`，`电磁检测方案.md`、`任务书缺口清单.md`、`图片/` 迁入 `docs/`；全库引用与“底板”术语改为“主板”/ 剩余：git 提交（待用户确认）、硬件到货实测
- 目标：提交全部改动 / 已完成：两次 git 提交（`feat` 外设最终配置与生成代码；`docs` 文档同步、去历史与目录重组及三文件）+ 课程任务书与实施方案提交 / 剩余：硬件到货实测
- 目标：建立 `code/` 模块框架 / 已完成：参考 g431-drive 创建 `headline.h` 及 `app`、`spi`、`motor`、`pid`、`encoder`、`em_track`、`vofa`、`menu` 共 17 个 `.c/.h` 文件（接口声明 + 占位实现），armclang 语法检查通过 / 剩余：确认是否补 `isr`、`uart`、`key`、参数/控制层；Keil 挂载与模块实现
- 目标：补齐缺失模块并拆分 SPI / 已完成：新增 `isr`、`uart`、`key`、`app_params`、`ctrl_speed`、`ctrl_steer`；原 `spi` 拆为 `imu963ra` 与 `ips200pro`；`headline.h` 改 include CubeMX 生成 `spi.h` 及各模块头；共 31 文件，armclang 语法检查通过；规划/CLAUDE/README 软件目录同步为 `code/` 模块布局 / 剩余：Keil 挂载与模块实现
- 目标：精简模块划分 / 已完成：`ctrl_speed` 与 `ctrl_steer` 合并为 `ctrl.c/.h`；`menu` 改为 `screen.c/.h`（屏幕显示，非仅菜单）；`headline.h`、文档与计划同步；共 29 文件，armclang 语法检查通过 / 剩余：Keil 挂载与模块实现
- 目标：将 `code/` 挂入 Keil 工程并验证编译 / 已完成：Keil 工程新增 `code` 组（29 文件）、IncludePath 末尾追加 `..\code`；2026-12-16 23:52 重建全部源码 0 Error / 0 Warning（Code=44150 B）；uvprojx/uvoptx 同步更新；文档与计划同步 / 剩余：`main.c` 接入 app 入口与各模块实现
- 目标：修复 VS Code clangd 误报 / 已完成：用 `keil-clangd-setup` 按 uvprojx 生成 `.clangd` 与 `compile_flags.txt`（含 `code` 路径、3 宏、ARM GCC newlib），`clangd --check` 通过（STATUS=GENERATED+VERIFIED）；文档与计划同步 / 剩余：`main.c` 接入 app 入口与各模块实现
- 目标：实现 `app.c` 初始化序列 / 已完成：`app_init` 按 参数表→调试串口→480 MHz 时钟自检→按键/编码器/电磁/IMU/屏/显示/控制→电机→启动 TIM6 1 kHz 中断 顺序调用各模块；用户改为单行 `if` 风格并保留；armclang/clangd 检查通过 / 剩余：`main.c` 接 `app_main` 与各模块实现
- 目标：接入 `main.c` 并验证编译 / 已完成：用户已在 `Core/Src/main.c` USER CODE 区加入 `#include "headline.h"` 与 `app_init()`；2026-12-17 00:13 Keil 增量构建 0 Error / 0 Warning（Code=44592 B、RO=752 B、RW=16 B、ZI=5080 B）/ 剩余：`app_main()` 接入主循环与模块实现
- 目标：处理 clangd 聚合头提示并重跑配置脚本 / 已完成：`headline.h` 每条 include 加 `// IWYU pragma: export`，消除 `app.c` 的 unused-includes 提示；重跑 `keil-clangd-setup` 得到 `STATUS=GENERATED+VERIFIED scope=clangd-config`，配置与上一版一致（`.bak` 已被 gitignore）/ 剩余：模块实现

## 2026-12-17

- 目标：按参考工程习惯与用户决策调整控制调度口径 / 已完成：用户改 TIM6 周期为 4999（5 ms，200 Hz），确定速度环 5 ms、转向环 10 ms；方案改为采样/解算/闭环全部在 TIM6 中断内直做（软件触发 ADC 轮询，不用 TIM7/DMA），转向环采用知识库双PD（err + 陀螺仪 Z 轴角速度），主循环只跑状态机/按键/屏幕/串口；同步 `docs/二级项目整体方案规划.md` v0.5、`docs/软件配置方案.md` v0.3、`CLAUDE.md`、`README.md`；`pid.[ch]` 换为知识库三形式模块，`app_params.[ch]` 扩展双PD 参数，`isr.c` 落 5 ms/10 ms 调度，`app.c` 落 `app_main()` 慢任务并接入 `main.c`；arm-none-eabi-gcc 语法检查与 Keil 增量构建均 0 Error / 0 Warning（Code=44760 B、RO=752 B、RW=16 B、ZI=5088 B）/ 剩余：`code/` 各模块实现、硬件实测

- 目标：按键扫描周期化与装车标定项文档化 / 已完成：`app_main` 用 `HAL_GetTick` 时间片调度按键扫描 10 ms、屏幕刷新 50 ms（不阻塞）；`em_track.h` 改为逻辑 Rank 枚举、`encoder/motor/ctrl/app_params/key` 头注释与 `电磁检测方案.md`、`主板设计方案.md`、`二级项目整体方案规划.md` v0.6、`软件配置方案.md`、`CLAUDE.md` 去除物理位置/轴向预设并补装车标定项；Keil 增量构建 0 Error / 0 Warning（Code=44776 B、RO=752 B、RW=16 B、ZI=5088 B）/ 剩余：`code/` 各模块实现、硬件到货实测与装车标定
- 目标：按全局代码可读性要求审查现有代码并更新文档 / 已完成：全局 `CLAUDE.md` §4 新增「代码可读性」；审查 `code/` 与 `main.c` USER CODE，修改 `isr.c`（`STEER_TICK_DIVIDER` 命名常量、中断上下文与共享资源注释）、`app.c`（`key_last_ms`/`screen_last_ms` 命名、空行）、`ctrl.h`（`TrackElement` 注释、去掉物理左右假设）、`app_params.h`（增益按每次调用计）、`vofa.h`（协议常量具名）、`pid.h`/`em_track.h`/`screen.h`/`ips200pro.h`/`isr.h` 注释与返回契约；文档同步（体积数字不变，CLAUDE/README/方案无需改）；Keil 增量构建 0 Error / 0 Warning（Code=44808 B、RO=752 B、RW=16 B、ZI=5088 B）/ 剩余：`code/` 各模块实现、硬件到货实测与装车标定
- 目标：速度环切增量式 PID、按键换知识库按键扫描、更新知识库说明 / 已完成：`pid.h`/`ctrl.h`/`ctrl.c`/`app_params.h` 改增量式 PID 注释与参数（增 `speed_dead`，保留用户加的 `speed_kd`）；`key.[ch]` 换为知识库四键状态机（单击/双击/长按，`key_read()` 10 ms 固定周期，PE2–PE5 上拉低有效）；`app.c` 用 `KEY_SCAN_PERIOD_MS` 时间片调用并注明无符号差值回绕安全；知识库 `模块/按键扫描.md` 补 while 时间片用法与依赖/坑说明，check.py 通过（❌0 / ⚠️0 / 📋3 既有提示），提交 6f85fc0；项目文档同步增量式 PID 与体积数字；Keil `-j0` 增量构建 0 Error / 0 Warning（Code=45712 B、RO=784 B、RW=16 B、ZI=5136 B）/ 剩余：`code/` 其余模块实现、硬件实测与装车标定（用户已确认保留 `ctrl.c`：`pid.c` 维持知识库纯算法模块，控制层在 `ctrl.c` 实现）
- 目标：移植 IPS200PRO 屏幕驱动与最小自检界面 / 已完成：按逐飞协议实现 `code/ips200pro.[ch]` 子集（阻塞 SPI3 发送、8 字节小端头显式组包、系统参数/通用操作/PAGE/LABEL/TABLE/WAVEFORM 写接口；UTF-8 + 16 号字 + 优化开、CRC 关；跳过 INT 等待与无 MISO 的读取类接口；修正 `vsnprintf` 返回值越界与 CRC 字段未初始化）；`code/screen.c` 自检页（竖屏、背光 100、标题「IPS200PRO 自检」+ 绿色「驱动自检 OK」、中文显示行、刷新计数、运行时间）；`app.c` 检查 `ips200pro_init()` 后条件调用 `screen_init()`；`headline.h` 增 `<stdarg.h>`；文档同步状态、构建体积、自检判据；Keil `-j0` 增量构建 0 Error / 0 Warning（Code=53144 B、RO=896 B、RW=16 B、ZI=5224 B），clangd `--check` 0 errors，二进制确认 UTF-8 字符串保留 / 剩余：正式屏幕仪表盘、`code/` 其余模块实现、硬件到货实测与装车标定
- 目标：补齐 IPS200PRO 全部可移植写接口 / 已完成：`ips200pro.[ch]` 增 METER / CLOCK / PROGRESS_BAR / CALENDAR / IMAGE（分片显示、叠加线条/矩形）/ CONTAINER 与 `set_date` / `set_time` / `set_parent` / `set_crc_state`、CRC 编译开关（默认关）；与参考头文件函数比对仅剩 4 个依赖 MISO 的读取接口；同步文档与三文件；Keil `-j0` 0 Error / 0 Warning（Code=53192 B、RO=896 B、RW=16 B、ZI=5224 B），clangd `--check` 0 errors / 剩余：正式屏幕仪表盘（可含动画）、`code/` 其余模块实现、硬件到货实测与装车标定
- 目标：实现 USART1 调试串口与 VOFA JustFloat 波形（用户确认：115200 8N1、中断 + 环形缓冲、仅 JustFloat、串口命令仅停车类、调参走屏幕菜单）/ 已完成：方案依据 115200 下 8 通道 JustFloat @100 Hz 占约 31% 带宽；`uart.[ch]` 实现 TX 512 B / RX 128 B 环形缓冲 + `HAL_UART_Transmit_IT`/`HAL_UART_Receive_IT` 非阻塞收发与 `uart_tx_free()`；`vofa.[ch]` 实现 JustFloat 组帧与小端帧尾、发送前整帧空间判断（空间不足整帧丢弃）；`isr.c` 增 `HAL_UART_RxCpltCallback`/`TxCpltCallback`/`ErrorCallback` 转调 uart；`ctrl.[ch]` 增 `CtrlDebug` 诊断快照、`ctrl_get_debug()`、停车锁存 `ctrl_request_stop()`/`ctrl_release_stop()`（TIM6 停车拍 `motor_stop_all()`）；`app.c` 增 10 ms 串口任务（解析文本行 `stop`、100 Hz 发 8 通道 `CtrlDebug` 波形，不回显文本）；同步 `docs/软件配置方案.md`、`docs/二级项目整体方案规划.md`、`docs/主板设计方案.md`、`CLAUDE.md`、`README.md` 与三文件；Keil `-j0` 增量构建 0 Error / 0 Warning（Code=59128 B、RO=904 B、RW=16 B、ZI=5944 B ≈ 58.6 KB Flash），clangd `--check` 5 个文件 0 errors / 剩余：硬件到货后无线 DAP 透传实测、正式屏幕菜单与其余模块实现
- 目标：整理更新项目文档并核对跨文档口径 / 已完成：`docs/主板设计方案.md` 升 v0.3（主板范围去掉调试串口、电源/VREF 口径、走线电流、扩展引脚、评审清单与待确认项）、`docs/二级项目整体方案规划.md` 升 v0.7（IMU 架构图、电源/VREF、Flash 体积）、`docs/电磁检测方案.md` 升 v0.4（版本行去历史、通道建议标注）、`docs/软件配置方案.md` 升 v0.4（对应方案 v0.7）、`docs/任务书缺口清单.md` 同步固件状态与 `code/` 模块名、`CLAUDE.md` 修正构建日志路径与屏 INT 驱动表述；代码未改，无需重新编译 / 剩余：`code/` 其余模块实现、硬件到货实测与装车标定
- 目标：确定电源方案并同步文档（用户 2026-12-17 确认：采用 TB6612 模块供电）/ 已完成：`docs/主板设计方案.md` 升 v0.4，§2.1 改为单一「TB6612 模块供电」方案（J3 的 5 V/3.3 V 输出，模拟 3.3 V 独立 LDO 从模块 5 V 取电；数字 3.3 V 负载约 190 mA、模拟约 20 mA），更新 2.2 电源域原则、4.1/4.2/4.3 供电表述、评审清单与待确认项（J3 额定电流与堵转 5 V 跌落）；`docs/二级项目整体方案规划.md` 升 v0.8（能量流、3.2 电源描述）；`docs/电磁检测方案.md` 升 v0.5（7 节电源分路）；`docs/软件配置方案.md` 升 v0.5（对应方案 v0.8）；未改代码 / 剩余：`code/` 其余模块实现、硬件到货实测与装车标定
- 目标：精简主板设计方案接口章节（用户要求删去 4.7 烧录与调试、4.8 蜂鸣器、4.9 扩展与预留）/ 已完成：删除三节，并清理其余零散提及（引脚总表蜂鸣器行、主板包含项中的蜂鸣器焊盘/扩展排针/调试串口、负载估算蜂鸣器备注、评审清单蜂鸣器与烧录口条目、待确认项烧录口表述）；移除 `docs/任务书缺口清单.md` 中“见 `主板设计方案.md` 4.9”的引用；同步去除 `docs/二级项目整体方案规划.md` / `docs/软件配置方案.md` 中“主板预留焊盘可不焊”；主板设计方案升 v0.6；未改代码 / 剩余：`code/` 其余模块实现、硬件到货实测与装车标定

## 当前阶段复述

- 目标：完成 CubeMX 配置、文档同步、代码框架、初始化与控制节拍骨架、按键扫描、屏幕驱动与串口调试链路 / 已完成：外设配置、文档重组、`code/` 14 模块框架挂 Keil、clangd 配置、`app_init` / `app_main` 接入 `main.c`、TIM6 5 ms 节拍调度与知识库 PID 模块落盘、主循环时间片调度（按键 10 ms / 屏幕 20 Hz / 串口调试 100 Hz）、装车标定项文档化、速度环改增量式 PID 与知识库按键扫描实现、IPS200PRO 协议屏驱动全部写接口与最小自检界面、USART1 中断环形缓冲收发与 VOFA+ JustFloat 波形（8 通道 @100 Hz）及 `stop` 停车命令（2026-12-17 构建 0 Error / 0 Warning，Code=59128 B ≈ 58.6 KB）、项目文档整理同步（主板设计方案 v0.4 / 方案 v0.8 / 电磁检测方案 v0.5 / 软件配置方案 v0.5 / 任务书缺口清单 / CLAUDE）与电源方案定案（TB6612 模块供电）/ 剩余：其余模块实现、屏幕菜单调参与正式仪表盘，硬件到货后按 `docs/软件配置方案.md` 第 6 节实测（含无线 DAP 串口透传）并完成装车标定
