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

## 当前阶段复述

- 目标：完成 CubeMX 配置、文档同步、代码框架与初始化接入 / 已完成：外设配置、文档重组、`code/` 14 模块框架挂 Keil、clangd 配置、`app_init` 实现并接入 `main.c`（2026-12-17 00:13 构建 0 Error / 0 Warning，Code=44592 B）/ 剩余：`app_main()` 接入主循环与模块实现，硬件到货后按 `docs/软件配置方案.md` 第 6 节实测
