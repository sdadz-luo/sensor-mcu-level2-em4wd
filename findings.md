# 调研结论（findings）

> 过程与外部结论只记于此，每条标注来源；项目文档只写最终结论。

## 硬件与 CubeMX 约束

- **SPI123 内核时钟上限**：CubeMX 6.17 H7 设备库 `SPI123Freq_Value` Max：VOS0 200 MHz、VOS2 150 MHz、VOS3 100 MHz。SPI Prescaler 只分频最终 SCK，不改变内核时钟合法性；PLL1Q（480 MHz）不能作 SPI123 时钟源。来源：`D:\cubeMX\db\mcu\IP\RCC-STM32H7_rcc_v1_0_Modes.xml`（2026-12-16 读取）。
- **SPI 时钟可行方案**：PLL3P 60 MHz（PLL3 M=5/N=48/P=4，HSE 25 MHz → VCO 240 MHz）→ SPI2 /8 = 7.5 MHz（LSM6DSR 上限 10 MHz）、SPI3 /2 = 30 MHz（IPS200PRO 参考上限 40 MHz）。来源：CubeMX 配置 + 方案文档。
- **H7 ADC 采样时间档位**：仅 1.5 / 2.5 / 8.5 / 16.5 / 32.5 / 64.5 / 387.5 / 810.5 cycles，无 47.5（47.5 是 STM32G4 档位）；16 位模式要求 ≥8.5 周期。来源：`Drivers/STM32H7xx_HAL_Driver/Inc/stm32h7xx_hal_adc.h`（`ADC_SAMPLETIME_*` 与 `IS_ADC_SAMPLE_TIME`）。
- **ADC 16 位时钟上限**：≤50 MHz；PLL2 M=5/N=48/P=6 → 40 MHz。来源：方案文档 + CubeMX 约束。
- **TIM1 Output Compare Preload**：H7 HAL `TIM_OC_InitTypeDef` 无 OCPreload 字段，CubeMX 界面中也没有该选项；需在启动 PWM 前调用 `__HAL_TIM_ENABLE_OCxPRELOAD(&htim1, TIM_CHANNEL_x)`。来源：`Drivers/STM32H7xx_HAL_Driver/Inc/stm32h7xx_hal_tim.h`（结构体定义与宏）。
- **CubeMX 自动时钟求解**：弹窗 "Do you want to run automatic clock issues solver?" / "Resolve Clock Issues" 会重算 PLL M/N/P（实际把 480 MHz 改成 75 MHz：PLL1 M=2/N=12、VOS3、FLASH_LATENCY_1，TIM1 5.31 kHz、TIM6 312.5 Hz、SPI 1.17 MHz）；出现时钟红色必须手动修正并选 No。来源：CubeMX 会话与 `.ioc` diff。
- **生成代码事实**（2026-12-16 22:35 生成/编译）：
  - `main.c`：`SystemClock_Config` PLL1 M=5/N=192/P=2/Q=2/R=2、VOS0、FLASH_LATENCY_4、AHB/APB1/2/3/4 全 DIV2；`PeriphCommonClock_Config` PLL3 5/48/4、`Spi123ClockSelection = RCC_SPI123CLKSOURCE_PLL3`。
  - `adc.c` `HAL_ADC_MspInit`：PLL2 5/48/6、`AdcClockSelection = RCC_ADCCLKSOURCE_PLL2`；4 Rank `SamplingTime = ADC_SAMPLETIME_64CYCLES_5`。
  - `spi.c`：`BaudRatePrescaler` = `SPI_BAUDRATEPRESCALER_8`（SPI2）、`SPI_BAUDRATEPRESCALER_2`（SPI3）。
  - `tim.c`：TIM3/4/5/8 `IC1Filter = 3`、`IC2Filter = 3`；编码器 Pull-up / Medium；TIM1 引脚 Very High。
  - `usart.c` / `stm32h7xx_it.c`：`HAL_NVIC_SetPriority(USART1_IRQn, 2, 0)`、`USART1_IRQHandler` 存在。
  - `gpio.c`：PE2–PE5 Pull-up；PE10/PE12/PB12 初始 `GPIO_PIN_SET`。
  - Keil 构建（22:35）：0 Error / 0 Warning；Code=44150 B、RO=754 B、RW=16 B、ZI=5080 B（≈43.9 KB Flash，128 KB 的 34%）；`useUlib=1`（MicroLIB）、调试器 `CMSIS_AGDI.dll`（DAP-Link）。
- **引脚决定（用户 2026-12-16）**：不使用 PB4（屏 INT 不接）；蜂鸣器不配置（PE8 预留、CubeMX 未分配）。风险：`docs/主板设计方案.md` 4.5 指出 INT 悬空可能导致通信失败；驱动移植跳过 INT 等待，硬件到货实测确认，失败可飞线至空闲 PB4 或改板。
- **参考实现注记**：逐飞 `zf_device_ips200pro.c` SPI Mode 0、无 MISO；`zf_device_imu963ra.c` SPI Mode 0（GBK 编码，只读，勿复制原文件）。来源：项目 CLAUDE.md / 方案文档。

## `.ioc` 关键键值（2026-12-16 22:34 保存）

- 时钟：`RCC.DIVM1=5`、`DIVN1=192`、`SYSCLKFreq_VALUE=480000000`、`DIVM2=5/DIVN2=48/DIVP2=6`、`DIVM3=5/DIVN3=48/DIVP3=4`、`SPI123CLockSelection=RCC_SPI123CLKSOURCE_PLL3`、`SPI123Freq_Value=60000000`、`ADCFreq_Value=40000000`
- 外设：`SPI2.BaudRatePrescaler=SPI_BAUDRATEPRESCALER_8`、`SPI2.CalculateBaudRate=7.5 MBits/s`；`SPI3.BaudRatePrescaler=SPI_BAUDRATEPRESCALER_2`、`SPI3.CalculateBaudRate=30.0 MBits/s`；`ADC1.SamplingTime-0..3=ADC_SAMPLETIME_64CYCLES_5`；`NVIC.USART1_IRQn=true:2:0:...`；`TIM3/4/5/8.IC1Filter=3`、`IC2Filter=3`
- 未分配：PB4、PE8；TIM2 不在 `Mcu.IP*` 列表

## 参考实现注记

- 逐飞 `zf_device_ips200pro.c` SPI Mode 0、无 MISO；`zf_device_imu963ra.c` SPI Mode 0（GBK 编码，只读，勿复制原文件）。来源：项目 CLAUDE.md / 方案文档。
- **IPS200PRO 协议要点（2026-12-17，读取 `zf_device_ips200pro.[ch]` 并转 UTF-8）**：包头 8 字节 = command1、command2、CRC（关闭时 0）、widget id、uint32 小端 length（整包长度 = 8 + 定长字段 + 变长负载）；一次命令期间 CS 保持低，负载紧随定长字段；复位时序低 5 ms / 高 20 ms；参考驱动每次发送前等 INT 高（本工程跳过，PB4 不接）；读取类接口需 MISO（本工程 1LINE 无 MISO，不移植）；默认 GBK、16 号字、优化开、CRC 关；我方设 UTF-8 以匹配工程源码编码。参考实现中 `label_printf` / `table_cell_printf` 的 `vsnprintf` 返回值未钳位（超缓冲会越界读），且 CRC 关闭时 `check_crc8` 未初始化；移植实现已分别钳位与显式补零。
- **屏幕驱动实现（2026-12-17）**：`code/ips200pro.[ch]` 覆盖逐飞参考实现除读取类外的全部写接口（系统参数含日期/时间/父对象/CRC 开关、通用操作、PAGE/LABEL/TABLE/METER/CLOCK/PROGRESS_BAR/CALENDAR/WAVEFORM/IMAGE/CONTAINER；图像分片按单包 ≤4096 B；CRC 编译宏默认关）；写操作返回 `bool`，创建返回组件 ID；阻塞 `HAL_SPI_Transmit` 超时 100 ms。仅余 `get_information` / `get_date` / `get_time` / `get_free_stack_size` 4 个依赖 MISO 的读取接口未移植。`code/screen.c` 为最小自检界面（竖屏、背光 100、标题「IPS200PRO 自检」+ 四行：绿色「驱动自检 OK」、中文显示、刷新计数、运行时间）；`app_init` 在 `ips200pro_init()` 成功后调用 `screen_init()`。Keil `-j0` 构建 0 Error / 0 Warning（Code=53192 B、RO=896 B、RW=16 B、ZI=5224 B），clangd `--check` 0 errors；二进制中确认 UTF-8 字符串正确保留。无硬件/无 MISO/无 INT，实际点亮待硬件到货实测。
- **USART1 与 VOFA JustFloat 方案（2026-12-17，用户确认）**：115200 8N1 为 11.52 KB/s；JustFloat 帧长 `4N+4`，8 通道 36 B/帧 @100 Hz = 3.6 KB/s（31% 带宽），@200 Hz = 7.2 KB/s（63%）；选定 100 Hz、8 通道（左目标/左实际/右目标/右实际、电磁横偏、陀螺 z 角速度、转向差速输出、赛道元素，字段见 `CtrlDebug`）。知识库 `模块/VOFA+.md` 仅用于核对线格式（帧尾 `00 00 80 7F`）与坑位，未移植全量模块（用户只要 JustFloat 普通数据+波形图）。PC 端经 XTARK 无线 DAP 虚拟串口（USB CDC；PC 端口波特率通常仅虚拟参数，无线吞吐无公开资料，到货实测）。收发实现用 USART1 中断 + TX 512 B / RX 128 B 环形缓冲（`HAL_UART_Transmit_IT`/`HAL_UART_Receive_IT`），不用 DMA：115200、100 Hz 下 TX 约 3.6 k 字节/秒中断开销估算 <1% CPU，TIM6 优先级 0 可抢占 USART1 优先级 2；选 DMA 则需改 CubeMX 重新生成（会重置 Keil MicroLIB/调试器/优化等级）、缓冲定位 AXI SRAM 与 D-Cache 维护，当前收益可忽略，后续升 460800 或更高频率再评估迁 DMA。PC 端命令仅文本行 `stop\n`（主循环解析置 `ctrl_request_stop()` 锁存，TIM6 控制拍 `motor_stop_all()` 停车，恢复只由本地按键/屏幕 `ctrl_release_stop()`）；串口发送方向只发 JustFloat 帧、不回显文本（避免混入波形流）；调参走屏幕菜单（后续）。Keil `-j0` 构建 0 Error / 0 Warning（Code=59128 B、RO=904 B、RW=16 B、ZI=5944 B ≈ 58.6 KB Flash，46%），clangd `--check` 0 errors。
- 参考框架（`D:\project\Self-balancing-bicycle--Cygnus\g431-drive\code`）：扁平 `code/`，`headline.h` 聚合 HAL + 标准库 + 全部模块头，各 `.c` 仅 include `"headline.h"`；`app.c/h` 提供 `app_init()` / `app_main()` 供 `main.c` 调用；`isr.c` 集中 HAL 回调；`uart.c` 与 `vofa.c` 分层（uart 负责发送/printf，vofa 只组帧）；Keil 工程 `code` 组注册全部文件，IncludePath 末尾追加 `../code`（Core/Inc 在前，避免同名的 `Core/Inc/spi.h` 被 `code/spi.h` 遮蔽）。来源：参考工程 CLAUDE.md、headline.h、uvprojx。
- 本工程 `code/` 骨架（2026-12-16）：`headline.h` + 14 对 `.c/.h`（`app`、`isr`、`imu963ra`、`ips200pro`、`motor`、`encoder`、`em_track`、`pid`、`ctrl`、`app_params`、`key`、`screen`、`uart`、`vofa`）共 29 文件；原 `spi` 模块已拆为 IMU963RA 与 IPS200PRO 两个设备驱动，`headline.h` 直接 include CubeMX 生成的 `spi.h`（取 `hspi2/hspi3`）；速度环与方向环合并为 `ctrl`；`menu` 改为 `screen`（屏幕显示，汇总状态刷新，非仅菜单）。已挂入 Keil 工程（`code` 组 29 文件 + IncludePath 末尾 `..\code`），2026-12-16 23:52 重建 0 Error / 0 Warning（Code=44150 B，占位函数未增大体积）；`main.c` 尚未接入 `app_init`/`app_main`。
- 模块缺口评估结论（2026-12-16，用户确认补齐）：已补 `isr`（中断回调集中）、`uart`（USART1 驱动/printf 重定向）、`key`（五向按键扫描）、`ctrl_speed` / `ctrl_steer` / `app_params`（控制环与参数集中，后两控制环合并为 `ctrl`）；SPI 拆分为 `imu963ra` 与 `ips200pro`；`menu` 改为 `screen`。
- PWM 频率讨论（2026-12-16）：当前 17 kHz（TIM1 240 MHz / 14118 ≈ 17.0 kHz，ARR=14117）。17 kHz 为智能车电磁组避开 20 kHz 信号的经验/惯例值，不是唯一推导；15 kHz 同样可行（距 20 kHz 基波 5 kHz，30/45 kHz 谐波不落 20 kHz 带）；10 kHz 不推荐（二次谐波 = 20 kHz，占空比非 50% 时存在）；20 kHz 禁止（基波与赛道信号同频）。决定保持 17 kHz 不改。来源：项目方案文档 + 频域分析（本会话）。

## 工具链与编辑器

- VS Code clangd 报 `Call to undeclared function 'MX_*_Init'`（2026-12-17）：工程缺少 `.clangd` / `compile_flags.txt`，clangd 无 include 路径与宏（`USE_HAL_DRIVER`、`STM32H750xx`），头文件声明未解析，C99 隐式函数声明报错。用 `keil-clangd-setup` 的 `parse_uvprojx.py` 按 uvprojx 生成 `four-wheel-drive_electromagnetic_car/.clangd` 与 `compile_flags.txt`（Cortex-M7 + fpv5-d16 hard-float、3 个宏、6 条 include 路径含 `code`、ARM GCC newlib），`clangd --check` 验证 `main.c` / HAL ADC / `code/app.c` 0 配置与诊断错误（`STATUS=GENERATED+VERIFIED`）。`.clangd` 相对 `-I` 按源文件目录解析，子目录文件依赖 `compile_flags.txt`；两文件勿删，改 uvprojx 后重跑脚本。来源：keil-clangd-setup 脚本执行输出（2026-12-17）。
- clangd 聚合头提示（2026-12-17）：`app.c` 中 `#include "headline.h"` 被提示 `unused-includes`（`Included header headline.h is not used directly`）。`headline.h` 是纯聚合头、无自身声明，按参考工程做法给其每条 `#include` 加 `// IWYU pragma: export` 后消除；不要删除 .c 中的 `#include "headline.h"`。重跑 `keil-clangd-setup` 结果 `STATUS=GENERATED+VERIFIED scope=clangd-config`，`.clangd` / `compile_flags.txt` 内容与上一版一致（`.bak` 被 gitignore 的 `*.bak` 忽略）。
- 当前构建（2026-12-17 00:13）：`main.c` 接入 `headline.h` + `app_init()` 后 Keil 增量构建 0 Error / 0 Warning；Code=44592 B、RO=752 B、RW=16 B、ZI=5080 B（Flash ≈44.3 KB，占 128 KB 35%）。来源：`MDK-ARM/.../four-wheel-drive_electromagnetic_car.build_log.htm`。

## 文档口径

- 2026-12-16 用户要求：项目文档不留历史（不写检查过程、旧值、已解决条目、勘误叙述）；只写当前有效配置与结论。过程记录进 `progress.md` 与 git 历史。
- 项目布局：`task_plan.md` / `findings.md` / `progress.md` 放在项目根目录；项目文档与 `图片/` 放在 `docs/`。
- 文档改名（2026-12-16）：`方案规划.md` → `docs/二级项目整体方案规划.md`；`底板设计方案.md` → `docs/主板设计方案.md`；`CubeMX配置方案.md` → `docs/软件配置方案.md`；全文“底板”术语改为“主板”。
- 文档一致性核对（2026-12-17）：主板不引出调试串口（走核心板板载烧录口）；VREF 未从核心板排针引出，模拟 3.3 V 与数字 3.3 V 分路（主板设计方案 / 二级项目整体方案规划统一）；电机每路走线按 3.2 A 峰值、电池 VM 主回路按 12.8 A 瞬态校核；PE6/PE7 归入未引出（以核心板实物丝印为准，待画板前核对）；Flash 占用按 2026-12-17 构建更新为 Code=59128 B、RO=904 B、RW=16 B、ZI=5944 B（≈58.6 KB，46%）；`任务书缺口清单.md` 固件状态与 `code/` 模块名同步为现状；`CLAUDE.md` 命令行构建日志路径改为当前工程根目录。
- 电源方案定案（2026-12-17，用户确认）：采用 TB6612 四路驱动模块（带稳压版）J3 的 5 V/3.3 V 输出供电——5 V 经磁珠 + 10 µF + 100 nF 给核心板，3.3 V 给数字外设（编码器/IMU/屏/按键），电磁调理模拟 3.3 V 由独立 LDO（从模块 5 V 取电）+ π 型滤波分路；风险为堵转时 VM 跌落拉动 5 V（需实测 ≥ 4.5 V）与模块 LDO 发热。已同步主板设计方案 v0.4、方案 v0.8、电磁检测方案 v0.5、软件配置方案 v0.5。
- 调理供电接口调整（2026-12-17，用户确认）：主板不设模拟 LDO；TB6612 模块 J3 的 5 V 单独走一路经连接器送到调理板，调理板板载 LDO（≥ 100 mA，负载约 20 mA，压差 1.7 V 功耗约 34 mW）降 3.3 V + π 型滤波供运放，与数字 3.3 V 分路；J2 引脚 1/2 改为 +5 V / GND。已同步主板设计方案 v0.7、方案 v0.9、电磁检测方案 v0.6、软件配置方案 v0.6。
- 文档拆分（2026-12-17，用户指示）：新增 `docs/调理板设计方案.md` v0.1，把调理电路、电源、接口、逐级调试与风险独立成文；`docs/电磁检测方案.md` 升 v0.7 聚焦检测总体与线圈（原 4.5 接口约定 → 调理板方案第 5 节，原 6.1/6.3 → 调理板方案第 6 节，待确认项改第 10 节）。引用同步：主板设计方案 v0.8、二级规划 v0.10、软件配置方案 v0.7、任务书缺口清单、CLAUDE、README。
- 板间连接器定案（2026-12-17，用户指示）：主板与调理板之间用 XH2.54 6P 接插件，两侧各焊一个 XH 6P 座、6P XH 双头线连接；J2 引脚 1=+5 V、2=GND、3–6=CH1–CH4（原第 7 脚模拟地并入 GND）。已同步调理板设计方案 v0.2、主板设计方案 v0.9。
- 线圈直焊定案（2026-12-17，用户确认）：取消 J1 接插件，4 组线圈（8 线）直焊到调理板板边 CH1–CH4 焊盘（每组 2 脚无极性，靠近 RC 高通输入 R13/C21）；谐振电容仍焊在线圈端，焊后固定线束做应力释放；先单板逐级验证再焊线圈。已同步调理板设计方案 v0.3、电磁检测方案 v0.8。
- 参考实现原理图示例（2026-12-17，用户指示）：从 `龙哥开源/测控二级项目/报告/` 复制 `测量电路原理图.png`、`仿真电路.png`、`线圈轴.png`、`建模线圈盘.png` 到 `docs/图片/参考实现_*.png`（原目录 gitignore，故复制入库）；`电磁检测方案.md` 升 v0.9 嵌入线圈骨架实物图、线圈盘建模图、测量电路原理图；`调理板设计方案.md` 升 v0.4 嵌入测量电路原理图与 Multisim 仿真原理图并注明拓扑构成。待确认：参考原理图 R13 串联、C21 对地构成低通（参考报告称 C21 为旁路滤高频电容），与调理板方案 2.2 表“输入高通/滤工频低频”表述不一致。
- 输入网络定案（2026-12-17，用户确认 B1）：核对放大图，C21 在 R13 之前的源侧对地，R13 后接高阻同相端，故 C21 为旁路电容、R13 为限流电阻，不构成信号通路上的低通/高通；参考仿真（理想电压源，C1 并在源侧）未体现 C21 负载效应。参考图 6.2 nF 与线圈谐振电容并联会把 14.8 mH 线圈的 20 kHz 谐振拉到约 12.8 kHz、灵敏度损失大。决定保留“对地旁路 + 串联限流”接法，C21 改为 100–220 pF（20 kHz 容抗 36–80 kΩ，对谐振影响约 1.2–2.5%）；删除“输入高通 5 kHz / 三级选频”口径。已同步调理板设计方案 v0.5、电磁检测方案 v0.10。
- 硬件方案 docx 导出（2026-12-17）：由 `.md` 经 pandoc gfm→docx + python-docx 后处理（`.tmp/md2docx.py`）生成 `docs/docx/电磁检测方案.docx`（6 页）、`docs/docx/调理板设计方案.docx`（6 页）、`docs/docx/主板设计方案.docx`（8 页）；统一 A4 版式、黑体标题/宋体正文/Times New Roman、标题蓝、表格边框+表头底纹+跨页重复表头+按内容分配列宽、图片等比限宽与“图 N”图注、页脚“第 X 页 / 共 Y 页”；主板 ASCII 架构图在 docx 中重绘为结构图（NSimSun 制表符在 LibreOffice 渲染缺横线）；三份均通过 document-skills `validate.py` OOXML 校验。`.md` 仍为唯一事实源，改 md 后需重新生成 docx。
- 主板接口调整（2026-12-17，用户指示）：TB6612 模块排针直焊主板背面（不用 2×6 灰排线）；IMU963RA 接口改 2.54 mm 排母（8P，NC 不接）；五向按键每路加最简单 RC 滤波（1 kΩ 串联 + 按键节点对地 100 nF，MCU 内部上拉约 40 kΩ，τ≈4 ms，与 10 ms 扫描配合）。已同步主板设计方案 v0.10 并重新生成三份 docx。

## 外设驱动结论

- **IMU963RA 六轴驱动（2026-12-18，用户确认 Q1–Q8）**：只移植陀螺仪 + 加速度计，不移植磁力计（sensor hub）与 INT1 中断配置（主板 IMU INT 悬空）；保持 `imu963ra_init` / `imu963ra_read` 签名并新增 `imu963ra_is_ready`；`imu963ra_read` 一次 12 字节突发（0x22–0x2D）同时读六轴，换算为 g / dps 输出传感器原始轴（不做轴映射与符号翻转）；本次只做驱动模块，控制环/屏幕集成与零偏、轴映射、符号标定留后续。WHO_AM_I：逐飞驱动按 0x6B 校验且 4000 dps 配置字 0x51 只符合 LSM6DSR 的 4 位 FS_G 布局，ST 官方头 `LSM6DSR_ID=0x6BU`（LSM6DSO 为 0x6C），项目文档原写 0x6C/LSM6DSO 系记混；驱动兼容 0x6B/0x6C，文档口径改为 0x6B（LSM6DSR）。寄存器配置沿用逐飞默认（±8 g@52 Hz `CTRL1_XL=0x3C`、±2000 dps@208 Hz `CTRL2_G=0x5C`、`CTRL3_C=0x44` 为 BDU+IF_INC、`CTRL4_C=0x02` 为 lpf1_sel_g、`CTRL5_C`/`CTRL6_C`/`CTRL7_G=0x00`），仅 `CTRL9_XL` 由逐飞 0x01 改为 0x02 关闭 I3C（0x01 在官方定义为保留位）。初始化上电等 10 ms、复位等 2 ms、WHO_AM_I 最多 5×10 ms 有限重试，失败返回 false 不阻塞启动。来源：ST `lsm6dsr-pid` / `lsm6dso-pid` 官方寄存器头（2026-12-18 读取）、逐飞 `zf_device_imu963ra.c`。构建：Keil `-j0` 0 Error / 0 Warning（Code=61560 B、RO=904 B、RW=16 B、ZI=5944 B ≈ 61.0 KB Flash，48%），clangd `--check` 0 errors。
- **四路编码器驱动（2026-12-18，用户确认修正）**：`code/encoder.[ch]` 实现 `encoder_init` / `encoder_update` / `encoder_get_delta`（原 `encoder_get_speed` 换算 m/s 已取消，用户 2026-12-18 确认改用原始计数调参）。`encoder_init` 清零计数后 `HAL_TIM_Encoder_Start(TIM_CHANNEL_ALL)`，失败进 `Error_Handler`（编码器是速度环反馈，不能静默降级）。TIM5（FL）32 位计数做无符号差；TIM3/TIM4/TIM8（FR/BL/BR）16 位计数取低 16 位做有符号差处理 65535→0 回绕。编码器为轮趣 MG513P30 霍尔版 13 ppr（AB 相，3.3–5 V）：× TI12 四倍频 = 52 计数/电机轴转，× 1:30 = 1560 计数/车轮转；5 ms 满速（366 rpm）增量约 48 计数（≪ int16 上限），1 计数/5 ms ≈ 0.0342 m/s（85 mm 轮），16 位回绕周期约 6.9 s；原按 GMR 500 ppr 的 60000 计数/轮推导作废。输出为原始计数方向，通道↔车轮位置与方向符号标定留装车后。构建：Keil `-j0` 0 Error / 0 Warning（Code=62256 B、RO=920 B、RW=16 B、ZI=5976 B ≈ 61.7 KB Flash，48%），clangd `--check` 0 errors。
