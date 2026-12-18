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
| 24 | 调理供电接口调整（用户 2026-12-17 确认）：主板不设模拟 LDO，TB6612 模块 J3 的 5 V 单独走一路经连接器送到调理板，调理板板载 LDO 降 3.3 V + π 型滤波；同步 `docs/主板设计方案.md` v0.7（§2.1 电源分配与隔离说明、4.3 电源行、5 布局、6 评审清单）、`docs/电磁检测方案.md` v0.6（1 节供电、4.3 运放说明与 BOM 增 LDO/磁珠/10 µF、4.4、4.5 J2 引脚 1/2 改 +5 V/GND、5 节电源、7 节电源分路）、`docs/二级项目整体方案规划.md` v0.9（能量流、3.2 电源描述）、`docs/软件配置方案.md` v0.6（对应方案 v0.9）；未改代码 | **Status:** complete |
| 25 | 拆分线圈与调理板文档（用户 2026-12-17 指示）：新建 `docs/调理板设计方案.md` v0.1（功能指标、链路与各级参数、运放供电与 BOM、电源设计（J2 输入 5 V + 板载 LDO 降 3.3 V）、布局、J1/J2 接口、调试验收、实施与交付物、风险）；`docs/电磁检测方案.md` 升 v0.7（聚焦检测总体与线圈：原理、线圈制作安装、调理板概要、系统扫描验收、抗干扰、FAQ、风险、待确认，节号重排）；同步引用：`docs/主板设计方案.md` v0.8（对应方案 v0.10）、`docs/二级项目整体方案规划.md` v0.10（3.4/第 4 节/17 kHz 节号）、`docs/软件配置方案.md` v0.7（对应方案 v0.10）、`docs/任务书缺口清单.md`、`CLAUDE.md`、`README.md`；未改代码 | **Status:** complete |
| 26 | 主板与调理板连接器定为 XH2.54 6P（用户 2026-12-17 指示）：两侧各焊一个 XH 6P 座、用 6P XH 双头线连接；J2 引脚改为 1=+5 V、2=GND、3–6=CH1–CH4（去掉原第 7 脚重复模拟地）；同步 `docs/调理板设计方案.md` 升 v0.2（5.2 接插件定义、BOM 接插件行、4 节 XH 线走线）、`docs/主板设计方案.md` 升 v0.9（4.3 接口说明、6 节评审清单）；未改代码 | **Status:** complete |
| 27 | 线圈改直焊（用户 2026-12-17 确认）：去掉 J1 接插件，4 组线圈（8 线）直接焊到调理板板边 CH1–CH4 焊盘（每组 2 脚无极性，靠近 RC 高通输入），谐振电容仍焊在线圈端，焊后做应力释放；同步 `docs/调理板设计方案.md` 升 v0.3（5.2 改「线圈直焊与主板连接器」、BOM 接插件仅剩 J2、7.1 步骤与 7.2 交付物同步）、`docs/电磁检测方案.md` 升 v0.8（第 4 节接口表述）；未改代码 | **Status:** complete |
| 28 | 补充参考实现原理图示例（用户 2026-12-17 指示）：从 `龙哥开源/测控二级项目/报告/` 复制 4 张示例图到 `docs/图片/`（`参考实现_测量电路原理图.png`、`参考实现_运放仿真电路.png`、`参考实现_线圈轴实物.png`、`参考实现_线圈盘建模.png`）；`docs/电磁检测方案.md` 升 v0.9（3.1 线圈骨架实物图、3.4 线圈盘建模图、4 节参考实现测量电路原理图、参考节注明出处）；`docs/调理板设计方案.md` 升 v0.4（2.1 参考实现测量电路原理图与构成说明、2.2 参考实现 Multisim 仿真原理图、参考节注明出处）；未改代码 | **Status:** complete |
| 29 | 输入 RC 网络定为 B1 口径（用户 2026-12-17 确认）：保留参考实现“对地旁路 + 串联限流”接法，C21 由 6.2 nF 改为 100–220 pF（仅高频旁路，20 kHz 容抗 36–80 kΩ，对谐振影响约 1.2–2.5 %，避免参考图 6.2 nF 与线圈谐振电容并联把 20 kHz 谐振点拉到约 12.8 kHz）；删除“输入高通 5 kHz / 三级选频”表述；同步 `docs/调理板设计方案.md` 升 v0.5（2.1 链路与图注、2.2 参数表与输入网络说明、BOM C21、4 节、5.2、7.2 抗干扰表述）、`docs/电磁检测方案.md` 升 v0.10（第 4 节链路、第 6 节选频与旁路、FAQ）；未改代码 | **Status:** complete |
| 30 | 生成三份硬件方案 docx 版（用户 2026-12-17 要求发给别人）：`docs/docx/电磁检测方案.docx`（6 页）、`docs/docx/调理板设计方案.docx`（6 页）、`docs/docx/主板设计方案.docx`（8 页），由对应 `.md` 经 pandoc + python-docx 排版脚本 `.tmp/md2docx.py` 生成（A4、中文标题/正文、表格列宽与表头重复、图片等比缩放与图注、页脚页码、主板 ASCII 架构图重绘为结构图）；三份均通过 skill `validate.py` 校验；`.md` 仍为唯一事实源 | **Status:** complete |
| 31 | 主板接口三项调整（用户 2026-12-17 指示）：TB6612 模块排针直焊主板背面（不用 2×6 灰排线）、IMU963RA 接口改 2.54 mm 排母、五向按键每路加最简单 RC 滤波（1 kΩ 串联 + 100 nF 对地，内部上拉，τ≈4 ms）；同步 `docs/主板设计方案.md` 升 v0.10（引脚总表、1 节、4.1/4.2/4.4/4.6、5 节、6 节评审清单、7 节待确认项），并重新生成三份 docx（validate.py 通过，主板仍 8 页）；未改代码 | **Status:** complete |
| 32 | 移植 IMU963RA 六轴驱动（用户 2026-12-18 确认 Q1–Q8）：实现 `code/imu963ra.[ch]`（不移植磁力计 sensor hub 与 INT1 配置；保持 `imu963ra_init` / `imu963ra_read` 并增 `imu963ra_is_ready`；单次 12 字节突发读取六轴并换算 g / dps、输出原始轴；WHO_AM_I 接受 0x6B（LSM6DSR）与 0x6C；沿用逐飞量程/ODR/滤波配置，CTRL9_XL 修正为 0x02；有限重试 5 次）；同步 `docs/软件配置方案.md` 升 v0.8、`docs/二级项目整体方案规划.md` 升 v0.11（磁力计不移植口径）、`docs/主板设计方案.md` 升 v0.11（磁场表述改振动，重新生成 docx）、`docs/任务书缺口清单.md`、`CLAUDE.md`、`README.md` 与三文件；Keil `-j0` 0 Error / 0 Warning（Code=61560 B、RO=904 B、RW=16 B、ZI=5944 B ≈ 61.0 KB），clangd `--check` 0 errors | **Status:** complete |
| 33 | 实现四路编码器驱动（用户 2026-12-18 指示）：`code/encoder.c` 按 `encoder.h` 实现四路启动（TIM5/3/4/8，计数清零后启动，失败进 `Error_Handler`）、5 ms 计数增量读取（TIM5 32 位无符号差；TIM3/4/8 低 16 位有符号差处理回绕）并按 GMR 500 ppr×四倍频×1:30、85 mm 轮换算 m/s（0.000890 m/s/计数）；输出原始计数方向，轮位/方向标定留后续；同步 `CLAUDE.md`、`README.md`、`docs/任务书缺口清单.md` 与三文件；Keil `-j0` 0 Error / 0 Warning（Code=62272 B、RO=920 B、RW=16 B、ZI=5976 B ≈ 61.7 KB），clangd `--check` 0 errors | **Status:** complete |
| 34 | 编码器口径修正（用户 2026-12-18 确认）：编码器为轮趣 MG513P30 霍尔版 13 ppr（非 GMR 500 ppr），×4 倍频 ×1:30 = 1560 计数/车轮转，5 ms 满速约 48 计数；驱动改用原始计数增量（`encoder_get_delta`，取消 m/s 换算）供速度环调参；同步 `docs/二级项目整体方案规划.md` 升 v0.12（电机/编码器计数口径、速度环反馈单位）、`docs/主板设计方案.md` 升 v0.12（对应方案版本，重新生成 docx）、`docs/软件配置方案.md` 升 v0.9、`docs/任务书缺口清单.md`、`CLAUDE.md`、`README.md` 与三文件；Keil `-j0` 0 Error / 0 Warning（Code=62256 B、RO=920 B、RW=16 B、ZI=5976 B ≈ 61.7 KB），clangd `--check` 0 errors | **Status:** complete |
| 35 | 实现电磁采样与电机驱动（用户 2026-12-18 指示）：`code/em_track.c`（ADC1 偏移+线性度校准、5 ms 软件触发 4 Rank 轮询采样、`em_track_get_raw`、逻辑分组 CH0+CH1 与 CH2+CH3 的差和比横偏量 err∈[-1,1]）与 `code/motor.c`（TIM1 CH1–4 预装载 + 启动、PD3–PD10 方向与 PD11 STBY；`motor_set_pwm` 直接接收带符号 CCR 比较值，`MOTOR_PWM_MAX=12000` = 85% 占空比，PID 输出直接作 PWM；`motor_stop_all`）；同步方案 v0.13（速度环 PID 输出直出 PWM 比较值 ±12000 / 85%）、主板 v0.13、软件配置 v0.10（重新生成 docx）、`CLAUDE.md`、`README.md`、`docs/任务书缺口清单.md` 与三文件；Keil `-j0` 0 Error / 0 Warning（Code=66416 B、RO=936 B、RW=16 B、ZI=5992 B ≈ 65.8 KB），clangd `--check` 0 errors | **Status:** complete |
| 36 | PWM 改为 16 kHz（用户 2026-12-18 手改 `.ioc` 与 `Core/Src/tim.c` 的 `TIM1.Period=14999`）：核对 PSC=0 下 240 MHz÷15000=16.0 kHz 与 `.ioc` 一致；`code/motor.h` 更新 `MOTOR_PWM_MAX=12750`（0.85×15000 整）与注释、`motor.c`/`app_params.h` 注释；同步方案 v0.14（PWM 16 kHz、ARR+1=15000、±12750 计数）、电磁检测方案 v0.11（与 20 kHz 间隔 4 kHz）、调理板 v0.6、主板 v0.14、软件配置 v0.11（重新生成三份 docx）、`CLAUDE.md` 与三文件；Keil `-j0` 0 Error / 0 Warning（Code=66416 B、RO=936 B、RW=16 B、ZI=5992 B ≈ 65.8 KB），clangd `--check` 0 errors | **Status:** complete |
| 37 | 全面审查精简不必要防御（用户 2026-12-18 指示）：清理 encoder/em_track/imu963ra/vofa/uart/key/ips200pro/ctrl/motor 中必然成立或重复的检查（id 越界、NULL、length、差和比限幅、重复空帧、重复 GPIO 上拉重配 `key_init`、私有 spi_send 校验、switch default 等），保留缓冲区与协议上限、硬件传输返回检查及关键初始化自检；同步 `CLAUDE.md`、`README.md` 与三文件；Keil `-j0` 0 Error / 0 Warning（Code=65944 B、RO=936 B、RW=16 B、ZI=5992 B ≈ 65.3 KB），clangd `--check` 0 errors | **Status:** complete |
| 38 | 统一速度/输出量纲并恢复 motor switch（用户 2026-12-18 指示）：`ctrl.h` 定义 `CTRL_COUNTS_PER_MPS=29.21f`（目标 m/s → 5 ms 原始计数增量，PID 误差用计数/5 ms；输出直接 PWM 比较值 ±12750，不限 ±1），`ctrl.h`/`app_params.h` 注释同步；`motor.c` 通道分派恢复 switch-case 并保留 default；同步方案 v0.15、主板 v0.15、软件配置 v0.12（重新生成 docx）与三文件；Keil `-j0` 0 Error / 0 Warning（Code=65944 B、RO=936 B、RW=16 B、ZI=5992 B ≈ 65.3 KB），clangd `--check` 0 errors | **Status:** complete |
| 39 | 文档与工作区整理（用户 2026-12-18 指示）：`CLAUDE.md` 五节补全当前编码器/电机/速度量纲/ADC 接口口径；方案 6 节目录注释同步实际驱动职责并升 v0.16、主板 v0.16、软件配置 v0.13（重新生成三份 docx）、`docs/任务书缺口清单.md` 编码器措辞更新；清理 `.tmp` 中间文件（保留目录）；三文件更新版本与构建记录，待提交 | **Status:** complete |
| 40 | 极简参数菜单 + 内部 Flash 追加日志保存（用户 2026-12-18 确认）：W25Q64 因核心板固定接 PD11/PD12/PD13/PE2 与现有引脚冲突且板已开不可用；改用 H750 内部 128 KB 扇区末尾 16 KB（0x0801C000–0x0801FFFF）只追加不擦除日志：记录 64 B（16 B 头 magic/version/size/seq/CRC32 + 24 B 六个 float：cruise/turn/steer_kp/kp2/kd/kd2），256 槽；自定义 scatter（IROM1 0x1C000、`.ramfunc` 放 AXI SRAM 0x24000000）使 Flash word 编程函数在 RAM 执行；`app_params_init/save/restore_defaults` + `screen_menu()` 上电阻塞菜单（主菜单/速度参数/转向环/系统，按键上/下直觉方向）；`app_init` 在 `screen_init` 后调用菜单；同步方案 v0.17、主板 v0.17、软件配置 v0.14、任务书缺口清单、CLAUDE、README 与三文件；Keil `-j0` 0 Error / 0 Warning（Code=71024 B、RO=1284 B、RW=16 B、ZI=6108 B ≈ 70.6 KB），clangd `--check` 0 errors | **Status:** complete |
| 41 | 代码审查与文档同步（用户 2026-12-18 指示）：`em_track.c` 修正 TIM6 中断（优先级 0）内 `HAL_ADC_PollForConversion` 依赖 SysTick（优先级 15）超时导致异常时卡死的问题——初始化校准后 `HAL_ADC_Start` 使能并保持 ADC 使能，5 ms 中断内仅 `HAL_ADC_Start` 重启扫描 + 逐 Rank 有界自旋等 `ADC_FLAG_EOC`（20000 次上限）+ `HAL_ADC_GetValue`，不再每拍 `HAL_ADC_Stop`；`app_params.c` 仅实际进入编程流程才推进 `s_next_slot` 并增记录 64 B 编译期尺寸检查；`screen.c` 保存失败提示改「保存失败(日志满/写错)」；修正 encoder/motor/key/imu963ra/ctrl 注释；同步 `docs/二级项目整体方案规划.md` v0.18、`docs/主板设计方案.md` v0.18、`docs/软件配置方案.md` v0.15（重新生成三份 docx）、`docs/任务书缺口清单.md`、`CLAUDE.md`、`README.md` 与三文件；Keil `-j0` 0 Error / 0 Warning（Code=69824 B、RO=1292 B、RW=16 B、ZI=6108 B ≈ 69.5 KB Flash），clangd `--check` 全部改动文件 0 errors | **Status:** complete |
| 42 | 电磁采样周期改为与转向环同拍 10 ms（用户 2026-12-18 指示）：保留单函数 `em_track_update()`，`isr.c` 将其移入 `STEER_TICK_DIVIDER` 分频分支，与 `ctrl_steer_update()` 同为 TIM6 每 2 拍（10 ms，100 Hz）调用（先采样解算后转向）；`em_track.c/.h` 与 `CLAUDE.md` 接口说明同步；`docs/二级项目整体方案规划.md` v0.19、`docs/主板设计方案.md` v0.19、`docs/电磁检测方案.md` v0.12、`docs/调理板设计方案.md` v0.7、`docs/软件配置方案.md` v0.16 同步并重新生成三份 docx（对应方案 v0.19）；三文件记录；Keil `-j0` 0 Error / 0 Warning（Code=69824 B、RO=1292 B、RW=16 B、ZI=6108 B ≈ 69.5 KB Flash），clangd `--check` 改动文件 0 errors；误差 `(A-B)/(A+B)` 单端非负天然 [-1,1]，total=0 返回 0，未做软件限幅 | **Status:** complete |
| 43 | 竞赛常见做法调研与周期内 5 次采样滤波（用户 2026-12-18 指示）：保留 `em_track_update()` 单函数与 10 ms（100 Hz，转向环同拍）周期，内部连续 5 轮 4 Rank 采样，逐通道去 1 最大/1 最小后对剩余 3 次求平均再算差和比（EOC 后等 EOS 确认序列结束再重启下一轮；任一轮超时丢弃整批保留上次值）；`em_track_get_raw()` 返回滤波后预归一化值；同步方案 v0.20、主板 v0.20、电磁检测方案 v0.13、调理板设计方案 v0.8、软件配置方案 v0.17（重新生成三份 docx）、CLAUDE、README 与三文件；Keil `-j0` 0 Error / 0 Warning（Code=70104 B、RO=1292 B、RW=16 B、ZI=6108 B ≈ 69.7 KB Flash），clangd `--check` em_track.c/.h 0 errors | **Status:** complete |
| 44 | 停车跳过采样与 ADC 失效处理（用户 2026-12-18 指示）：`ctrl.h/.c` 新增 `ctrl_is_stopped()`；`isr.c` 停车锁存期间跳过 `em_track_update()` 与 `ctrl_steer_update()`，仅保留速度环停车输出；`em_track.c/.h` 任一轮采样失败调用 `em_track_sample_invalid()` 清横偏并置无效，新增 `em_track_is_valid()`，`em_track_get_error()` 无效时返回 0，`em_track_get_raw()` 无效返回 false；核对 NXP 智能车项目（`ysu-znc-21-smarteyes`）确认其 5 ms PIT 中断内调用 `imu_get()` 阻塞读 IMU（LPSPI 无 tick 超时，故障同样会阻塞），据此修正 `imu963ra.h`/文档措辞（正常可在 TIM6 中断读取，HAL SPI 异常超时不生效）；同步方案 v0.21、主板 v0.21、软件配置 v0.18（三份 docx 重新生成校验）、CLAUDE、README 与三文件；Keil `-j0` 0 Error / 0 Warning（Code=70136 B、RO=1292 B、RW=16 B、ZI=6108 B ≈ 69.8 KB Flash），clangd `--check` 改动文件 0 errors | **Status:** complete |

## 下一步

1. 按模块实现 `code/` 其余模块（`ctrl` 控制环、正式仪表盘）；`app_init` / `app_main`、TIM6 5 ms 节拍、按键扫描、IPS200PRO 驱动与最小自检界面、上电参数菜单与内部 Flash 保存、双PD 模块、USART1 中断环形缓冲收发与 VOFA JustFloat 波形（8 通道 @100 Hz，`stop` 停车命令）、IMU963RA 六轴驱动、四路编码器计数驱动（原始计数，霍尔 13 ppr）、电磁四通道采样与横偏解算、TB6612 四路电机驱动已落；正式仪表盘待实现。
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
