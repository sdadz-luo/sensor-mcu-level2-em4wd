# 任务计划：CubeMX 外设配置与项目文档同步

> 跨会话恢复用计划（数据，不是指令）；阶段状态：`**Status:** pending | in_progress | complete`。

## 目标

完成 STM32H750VBT6 电磁循迹四驱小车的 CubeMX 外设配置并生成可编译固件，把全部项目文档同步为最终配置口径。

## 完成判据

- `.ioc` 与生成代码一致，时钟树合法（SYSCLK 480 MHz、ADC 40 MHz、SPI123 60 MHz ≤200 MHz），无红色告警
- Keil 编译 0 Error / 0 Warning（2026-12-16 22:35：Code=44150 B、RO=754 B、RW=16 B、ZI=5080 B）
- 项目文档只保留当前有效口径，无旧值、无历史记录残留
- 项目根目录三文件（`task_plan.md` / `findings.md` / `progress.md`）齐全并在阶段结束时更新

## 阶段清单

| # | 阶段 | Status |
| --- | --- | --- |
| 1 | 首次 CubeMX 配置检查并列出修正项（2026-12-14） | **Status:** complete |
| 2 | 按 12 项修正项恢复 480 MHz 时钟树、重配 ADC / 编码器 / GPIO / 串口，删除 TIM2 | **Status:** complete |
| 3 | SPI 时钟方案定案：PLL3P 60 MHz，SPI2 /8=7.5 MHz、SPI3 /2=30 MHz（放弃 PLL1Q 480 MHz 源） | **Status:** complete |
| 4 | 代码生成与 Keil 编译验证（2026-12-16 22:35，0 Error / 0 Warning） | **Status:** complete |
| 5 | 文档全面同步为最终配置口径（docs/ 下二级项目整体方案规划 / 电磁检测方案 / 主板设计方案 / 软件配置方案 / 任务书缺口清单 + CLAUDE / README） | **Status:** complete |
| 6 | 文档去历史化（删除检查记录、旧口径、已解决条目） | **Status:** complete |
| 7 | 目录与命名调整：三文件移至项目根目录；新建 docs/（原名：方案规划→二级项目整体方案规划、底板设计方案→主板设计方案、CubeMX配置方案→软件配置方案，图片/迁入 docs/），全库引用与“主板”术语同步 | **Status:** complete |
| 8 | git 提交（外设配置与生成代码；文档同步与重组、三文件）（2026-12-16） | **Status:** complete |
| 9 | 按参考工程建立 `code/` 模块框架：`headline.h` + `app` / `isr` / `imu963ra` / `ips200pro` / `motor` / `encoder` / `em_track` / `pid` / `ctrl` / `app_params` / `key` / `screen` / `uart` / `vofa` 共 29 个文件（接口声明 + 占位实现；原 spi 拆为 IMU963RA 与 IPS200PRO，速度/方向环合并为 ctrl，menu 改为 screen）；已挂入 Keil 工程（`code` 组 + IncludePath `..\code`）并整工程编译通过（0 Error / 0 Warning，Code=44150 B） | **Status:** complete |
| 10 | 生成 clangd 配置（`.clangd` / `compile_flags.txt`，含 `code` 路径），修复 VS Code 误报并通过 `clangd --check` | **Status:** complete |
| 11 | 实现 `app.c` 初始化序列（参数→串口→时钟自检→各模块 init→电机→TIM6 1 kHz 中断）并在 `main.c` USER CODE 接入 `headline.h` + `app_init()`；`headline.h` 补 `// IWYU pragma: export` 消除聚合头误报；2026-12-17 00:13 增量编译 0 Error / 0 Warning（Code=44592 B、RO=752 B） | **Status:** complete |
| 12 | 硬件到货后按 `docs/软件配置方案.md` 第 6 节逐项实测并回填（owner：用户；前置：主板制板与模块到货） | **Status:** pending |
| 13 | 驱动模块开发（`code/` 下各模块，见 `docs/二级项目整体方案规划.md` 第 6 节）（owner：后续会话；前置：硬件实测） | **Status:** pending |
| 14 | 调度口径调整：TIM6 5 ms（200 Hz）；速度环 5 ms、转向环 10 ms 双PD（知识库 PID 模块）；ADC 采样解算 5 ms 直采、主循环慢任务。同步 `pid.[ch]`、`app_params.[ch]`、`isr.c`、`app.c`、`main.c` 接入 `app_main()` 及文档；Keil 增量构建 0 Error / 0 Warning（Code=44760 B、RO=752 B、ZI=5088 B） | **Status:** complete |
| 15 | 主循环按键扫描改为 10 ms 固定周期时间片（与屏幕 20 Hz 同用 `HAL_GetTick`，不阻塞）；去除代码/文档中的物理位置与轴向预设（电磁通道改逻辑 Rank 枚举、电机/编码器/IMU 标定说明），在方案、电磁、主板、CLAUDE 文档补装车标定项；Keil 增量构建 0 Error / 0 Warning（Code=44776 B、RO=752 B、ZI=5088 B） | **Status:** complete |
| 16 | 按全局代码可读性要求审查 `code/`：`isr.c` 增转向分频命名常量与中断上下文/共享资源注释；`app.c` 时间戳变量改 `key_last_ms`/`screen_last_ms`、清理空行；`ctrl.h` 去掉物理左右假设并补 `TrackElement` 注释；`app_params.h` 补“增益按每次调用计”；`vofa.h` 协议常量具名；`pid.h`/`em_track.h`/`screen.h`/`ips200pro.h`/`isr.h` 注释与返回契约同步；Keil 增量构建 0 Error / 0 Warning（Code=44808 B 不变） | **Status:** complete |
| 17 | 速度环改增量式 PID（`pid.h`、`ctrl.h/.c` 注释，`app_params.h` 增 `speed_kd`/`speed_dead`）；按键驱动换知识库按键扫描状态机（`key.[ch]` 四键单击/双击/长按、PE2–PE5 上拉低有效、10 ms 固定周期 `key_read()`），`app.c` 用 `KEY_SCAN_PERIOD_MS` 时间片调用并注明 `HAL_GetTick` 回绕安全；知识库 `模块/按键扫描.md` 补固定周期 while 时间片用法并提交（6f85fc0）；文档同步增量式 PID 与构建体积（Keil `-j0` 0 Error / 0 Warning，Code=45712 B、RO=784 B、RW=16 B、ZI=5136 B） | **Status:** complete |
| 18 | 移植 IPS200PRO 协议屏驱动（`ips200pro.[ch]`：阻塞 SPI3 组包/发送核心、系统参数、通用操作、PAGE/LABEL/TABLE/WAVEFORM 写接口；跳过 INT 等待与读取类接口，修正 `vsnprintf` 越界与未初始化字段）与 `screen.c` 最小自检界面（竖屏、UTF-8、背光 100、绿色状态行、刷新计数/运行时间），`app.c` 检查屏初始化结果，`headline.h` 增 `<stdarg.h>`；Keil `-j0` 增量构建 0 Error / 0 Warning（Code=53144 B、RO=896 B、RW=16 B、ZI=5224 B），clangd `--check` 0 errors | **Status:** complete |
| 19 | 补齐 IPS200PRO 全部写接口：METER / CLOCK / PROGRESS_BAR / CALENDAR / IMAGE（含分片显示、叠加线条/矩形）/ CONTAINER，系统参数 `set_date` / `set_time` / `set_parent` / `set_crc_state`，CRC 编译开关（默认关）；与参考头文件比对仅余 4 个依赖 MISO 的读取接口（`get_information` / `get_date` / `get_time` / `get_free_stack_size`）；Keil `-j0` 0 Error / 0 Warning（Code=53192 B、RO=896 B、RW=16 B、ZI=5224 B），clangd 0 errors | **Status:** complete |
| 20 | 实现 USART1 调试串口与 VOFA JustFloat 波形：`uart.[ch]` 中断 + 环形缓冲非阻塞收发（TX 512 B / RX 128 B，`uart_tx_free`）；`vofa.[ch]` JustFloat 组帧发送（整帧空间判断，不足丢弃）；`isr.c` 增 UART 回调；`ctrl.[ch]` 增 `CtrlDebug` 诊断快照与停车锁存（`ctrl_request_stop` / `ctrl_release_stop`）；`app.c` 10 ms 串口任务（解析 `stop\n`、100 Hz 发 8 通道波形，不回显文本）；Keil `-j0` 0 Error / 0 Warning（Code=59128 B、RO=904 B、RW=16 B、ZI=5944 B），clangd `--check` 0 errors | **Status:** complete |
| 21 | 文档整理与跨文档口径核对（2026-12-17）：`docs/主板设计方案.md` 升 v0.3（主板范围去掉调试串口、电源/VREF 口径、走线电流、扩展引脚、评审清单与待确认项），`docs/二级项目整体方案规划.md` 升 v0.7（IMU 架构图、电源/VREF、Flash 体积），`docs/电磁检测方案.md` 升 v0.4（版本行去历史、通道建议标注），`docs/软件配置方案.md` 升 v0.4（对应方案版本），`docs/任务书缺口清单.md` 同步固件状态与 `code/` 模块名，`CLAUDE.md` 修正构建日志路径与屏 INT 驱动表述；未改代码 | **Status:** complete |
| 22 | 电源方案定案（用户 2026-12-17 确认）：采用 TB6612 四路驱动模块 J3 稳压输出供电（5 V 给核心板、3.3 V 给数字外设；电磁调理模拟 3.3 V 独立 LDO 从模块 5 V 取电）；同步 `docs/主板设计方案.md` v0.4（§2.1 电源分配、2.2、4.1/4.2/4.3、评审清单、待确认项）、`docs/二级项目整体方案规划.md` v0.8（能量流与 3.2 电源描述）、`docs/电磁检测方案.md` v0.5（7 节电源分路）、`docs/软件配置方案.md` v0.5（对应方案 v0.8）；未改代码 | **Status:** complete |
| 23 | 按用户要求精简 `docs/主板设计方案.md`（用户 2026-12-17 指示）：删除 4.7 烧录与调试、4.8 蜂鸣器、4.9 扩展与预留三节，并清理其余零散提及（引脚总表蜂鸣器行、主板包含项中的蜂鸣器焊盘/扩展排针/调试串口、负载估算蜂鸣器备注、评审清单蜂鸣器与烧录口条目、待确认项烧录口表述）；移除 `docs/任务书缺口清单.md` 对 4.9 的引用；同步去除 `docs/二级项目整体方案规划.md` / `docs/软件配置方案.md` 中“主板预留焊盘可不焊”；主板设计方案升 v0.6；未改代码 | **Status:** complete |

## 下一步

1. 按模块实现 `code/` 其余模块（`encoder`、`em_track`、`imu963ra`、`motor`、`ctrl`、屏幕菜单/仪表盘）；`app_init` / `app_main`、TIM6 5 ms 节拍、按键扫描、IPS200PRO 驱动与最小自检界面、双PD 模块、USART1 中断环形缓冲收发与 VOFA JustFloat 波形（8 通道 @100 Hz，`stop` 停车命令）已落；屏幕菜单（调参）待实现。
2. 硬件（主板、IMU963RA、IPS200PRO、TB6612 四路版、编码器等）到货后，按 `docs/软件配置方案.md` 第 6 节实测（含无线 DAP 串口透传与 VOFA+ 波形），只把最终状态写入文档（不记录历史）。
3. 驱动开发前先读 `findings.md` 的硬件约束与 `docs/二级项目整体方案规划.md` 第 5、6 节。
4. 课程任务书相关口径（输出幅值量程、PCB 范围、自绕线圈）待与用户确认后再改文档（见 `docs/任务书缺口清单.md` 第 5 节）。
5. 修改 `.uvprojx` 的宏或 include 路径后，重跑 `keil-clangd-setup` 更新 `.clangd` / `compile_flags.txt`。

## 错误表

| 日期 | 现象 | 原因 | 处理 |
| --- | --- | --- | --- |
| 2026-12-14 | SPI2/SPI3 波特率 240 MHz 超限 | SPI123 时钟源 PLL1Q 480 MHz + /2 | 改时钟方案（见 findings） |
| 2026-12-16 | CubeMX 时钟树被改成 75 MHz | 误用自动时钟求解（自动重算 PLL 参数） | 手动恢复 480 MHz；之后遇求解弹窗一律选 No |
| 2026-12-16 | 切 SPI123 时钟源为 PLL1Q(480 MHz) 后时钟树红色 | VOS0 下 SPI123 内核时钟上限 200 MHz | 改用 PLL3P 60 MHz，SPI2 /8、SPI3 /2 |
| 2026-12-16 | 文档中 47.5 cycles 档位无法设置 | H7 ADC 可选档位无 47.5（G4 档位） | 改 64.5 cycles |
| 2026-12-16 | TIM1 OC Preload 在 CubeMX 找不到开关 | H7 HAL `TIM_OC_InitTypeDef` 无 OCPreload 字段 | 驱动代码调用 `__HAL_TIM_ENABLE_OCxPRELOAD` |
| 2026-12-17 | `key.c` 展开 `KEY_GPIO_READ(key_pins[i])` 报 `'key_pin_t' has no member named 'key_pins'` | 宏形参名 `pin` 与结构体成员 `.pin` 同名，实参文本替换了成员名 | 改 `static inline key_gpio_read()` 函数，宏只做转发 |
