# 调研结论（findings）

> 外部结论与取舍依据只记于此，每条标注来源；项目文档只写最终结论。已被现行实现或文档取代的历史条目已删除，过程见 `progress.md` 与 git 历史。

## 硬件与 CubeMX 约束（STM32H7）

- **SPI123 内核时钟上限**：CubeMX 6.17 H7 设备库 `SPI123Freq_Value` Max：VOS0 200 MHz、VOS2 150 MHz、VOS3 100 MHz；SPI Prescaler 只分频 SCK，不改变内核时钟合法性；PLL1Q（480 MHz）不能作 SPI123 时钟源。来源：`D:\cubeMX\db\mcu\IP\RCC-STM32H7_rcc_v1_0_Modes.xml`。当前方案：PLL3P 60 MHz → SPI1 /2 = 30 MHz（屏）、SPI2 /8 = 7.5 MHz（IMU）、SPI3 /8 = 7.5 MHz（NRF24）。
- **H7 ADC 采样时间档位**：仅 1.5 / 2.5 / 8.5 / 16.5 / 32.5 / 64.5 / 387.5 / 810.5 cycles，无 47.5（G4 档位）；16 位模式要求 ≥ 8.5 周期且内核时钟 ≤ 50 MHz。来源：`Drivers/STM32H7xx_HAL_Driver/Inc/stm32h7xx_hal_adc.h`。当前 PLL2P = 40 MHz、64.5 cycles。
- **TIM1 Output Compare Preload**：H7 HAL `TIM_OC_InitTypeDef` 无 OCPreload 字段，CubeMX 无该选项；启动 PWM 前调用 `__HAL_TIM_ENABLE_OCxPRELOAD(&htim1, TIM_CHANNEL_x)`，更新占空比不出毛刺。来源：`stm32h7xx_hal_tim.h`。
- **CubeMX 自动时钟求解**：弹窗 `automatic clock issues solver` / `Resolve Clock Issues` 会重算 PLL M/N/P（曾把 480 MHz 改成 75 MHz）；出现时钟红色一律手动修正、弹窗选 No。来源：CubeMX 会话与 `.ioc` diff。
- **TIM6 中断内不能依赖 HAL 的 SysTick 超时**：TIM6 抢占优先级 0 高于 SysTick（HAL 默认 15），`HAL_GetTick()` 在 TIM6 中断内不推进。`em_track.c` 用有界自旋等 `ADC_FLAG_EOC`/`EOS` 并保持 ADC 使能；`imu963ra.c` 用 SPI2 寄存器有界轮询（`IMU963RA_SPI_SPIN_LIMIT`，逐字节 TXP/RXP + EOT，异常清标志并关闭 SPE）；`nrf24.c`/`tof.c` 使用 HAL 阻塞接口与 `HAL_GetTick`/`HAL_Delay`，只在主循环调用。来源：H7 HAL `stm32h7xx_hal_adc.c`、`stm32h7xx_hal_spi.c`、`stm32h7xx_hal_conf.h`（TICK_INT_PRIORITY=15）。
- **内部 Flash 参数日志**：H750 用户 Flash 仅 1 个 128 KB 扇区（Sector 0）；自定义 scatter `four-wheel-drive_electromagnetic_car.sct` 将 IROM1 限 `0x08000000–0x0801BFFF`（112 KB），末尾 16 KB（`0x0801C000–0x0801FFFF`）留作 `app_params` 追加日志（512 槽 × 32 B = 1 个 Flash word：8 B 头 magic 0xA5 / version=4 / seq / CRC32 + 24 B 六 float；只编程不擦除）。单 bank 编程时不能从 Flash 取指，编程函数放 `.ramfunc`（AXI SRAM `0x24000000`）；重新下载固件会擦除整扇区（含日志），跨烧录不保留。W25Q64 QSPI 因 /CS=PB6、CLK=PB2、IO0–IO3=PD11/PD12/PD13/PE2 与 STBY/BL 编码器/按键冲突且主板已开板，不可用。来源：核心板原理图、H750 参考手册、Keil map。
- **当前构建基线（2026-12-24）**：Keil `-j0` 0 Error / 0 Warning；Code=41380 B、RO=1116 B、RW=16 B、ZI=6500 B（Flash ≈ 40.4 KB / 128 KB = 31.6%）；`nrf24`/`tof`/`vl53l3cx` 已编译未接入 app，链接器裁剪。来源：Keil 构建日志与 map。

## 参考实现与外部协议注记

- **逐飞驱动参考**（只读，GBK）：`zf_device_ips200pro.c` SPI Mode 0、无 MISO；`zf_device_imu963ra.c` SPI Mode 0。来源：`D:\project\NXP\RT1064_Library-master\SeekFree_RT1064_Opensource_Library\libraries\zf_device\`。
- **IPS200PRO 协议要点**：包头 8 字节 = command1、command2、CRC（关闭时为 0）、widget id、uint32 小端 length；一次命令期间 CS 保持低，负载紧随定长字段；复位时序低 5 ms / 高 20 ms；INT 为通讯就绪输出（高电平才可接收数据，每包前等 INT 高；本工程接 PB4，超时 300 ms）；读取类接口需 MISO（SPI1 1-LINE 无 MISO，不移植）；参考实现默认 GBK、16 号字、优化开、CRC 关，本工程设 UTF-8。参考实现 `label_printf` / `table_cell_printf` 的 `vsnprintf` 返回值未钳位，移植实现已钳位并显式补零。来源：`zf_device_ips200pro.[ch]`。
- **参考工程结构**（`D:\project\Self-balancing-bicycle--Cygnus\g431-drive\code`）：扁平 `code/`，`headline.h` 聚合 HAL + 标准库 + 全部模块头，各 `.c` 仅 include `"headline.h"`；`app.c/h` 提供 `app_init()` / `app_main()`；`isr.c` 集中 HAL 回调；`uart.c` 与 `vofa.c` 分层。来源：参考工程 CLAUDE.md、headline.h、uvprojx。
- **USART1 与 VOFA**：115200 8N1 下 8 通道 JustFloat 36 B/帧 @100 Hz = 3.6 KB/s（31% 带宽）；收发用中断 + TX 512 B / RX 128 B 环形缓冲，不用 DMA（需改 CubeMX 且缓冲需避 DTCM、做 D-Cache 维护，当前收益可忽略）；PC 端文本行命令仅识别 `stop`；发送方向只发 JustFloat 帧，不回显文本。来源：带宽核算与 HAL 约束。
- **clangd**：`.clangd` / `compile_flags.txt` 由 `keil-clangd-setup` 从 `.uvprojx` 生成（Cortex-M7 + fpv5-d16 hard-float、3 宏、6 条 include 路径含 `code`），改宏或 include 路径后重跑；`headline.h` 为纯聚合头，每条 include 加 `// IWYU pragma: export` 消除 unused-includes；两文件勿删。来源：keil-clangd-setup 执行结果。
- **课程参考实现**：`龙哥开源/测控二级项目/报告/测控二级项目.pdf`（G431 + EG2132 + MPU6050，HAL）；线圈几何、谐振电容与调理电路参数取自其报告，示例图复制到 `docs/图片/参考实现_*.png`。

## 器件与固件取舍依据

- **电机/车轮**：轮趣 MG310P20（7.4 V 额定、建议 7–13 V，1:20 实际 1:20.409，空载 500±13% rpm、额定 400±13% rpm，额定扭矩 0.4 kgf·cm，额定 ≤ 0.5 A、堵转 ≤ 2.0 A、不可堵转，GMR 500 线 AB 相，PH2.0 6P，3 mm 轴 / 25 mm 支架）；实测车模 + 电机 511 g，65 mm 轮 ×4 = 142 g（总 653 g），85 mm 轮 ×4 = 409 g（总 920 g）。65 mm 方案四台额定推力 4.83 N、20° 坡额定可支撑总重约 1.33 kg（μr ≈ 0.03），余量约 0.68 kg 可容纳 3S 电池与电路；85 mm 方案余量约 0.10 kg 且转动惯量约为 5 倍，弃用。3S（11.1–12.6 V）按 7.4 V 额定线性外推：65 mm 轮 100% 占空比空载 2.55–2.90 m/s、额定 2.04–2.32 m/s，85% 限幅 2.17–2.46 / 1.73–1.97 m/s。本工程评估无堵转风险，不设软件堵转判断。来源：轮趣 MG310 参数表 / 商品页（2026-12-19 查证）、实测称重。
- **编码器与速度域**：GMR 500 ppr × TI12 四倍频 × 1:20.409 = 40818 计数/车轮转（标称 1:20 按 40000）；65 mm 轮周长 0.204 m，1 计数/5 ms ≈ 0.0010006 m/s，1 m/s ≈ 999.4 计数/5 ms；3S 空载 5 ms 增量约 2551–2895（85% 限幅 2168–2461），16 位计数器回绕周期约 113 ms，5 ms 读取安全。速度统一 m/s（float 不舍入，菜单 0.01 m/s 步进、两位小数、不设上限），Flash version=4。来源：电机规格与编码器计数核算。
- **IMU963RA**：LSM6DSR 六轴（WHO_AM_I 0x6B，兼容 0x6C），不移植磁力计 / sensor hub 与 INT1；陀螺零偏为 `imu963ra.c` 编译期常量 `IMU963RA_GYRO_BIAS_X/Y/Z_DPS`（静止采集均值 X=0.169706、Y=-0.310408、Z=-0.229547 dps），上电不做自动采样。来源：ST `lsm6dsr-pid` 寄存器头、逐飞 `zf_device_imu963ra.c`、桌面实测。
- **电磁与调理**：4 线圈横向一字排布，Φ14×40 mm 铁棒励磁，0.15 mm 线约 470 匝（参考实测 463/485/490/465 匝），LC 并联谐振 20 kHz；电机 PWM 16 kHz 与 20 kHz 信号错开 4 kHz；调理板 OPA4377 单 3.3 V 电源轨到轨，C21 100–220 pF 输入旁路、R13 5.1 kΩ 串联限流、C19 2.2 nF 低通（f_c ≈ 1.5 kHz）。OPM4A V3.3 参考原理图（SEEKFREE，RS824 与 OPA4377 兼容）归档于 `docs/原理图和尺寸图/电磁运放模块OPM4AV3.3原理图.pdf`。来源：参考报告、实测电感表、OPM4A 原理图。
- **F103 遥控器约束**：ADC 时钟上限 14 MHz → PCLK2 72 MHz /6 = 12 MHz；SPI2 挂 APB1 36 MHz /4 = 9 MHz（nRF24 ≤ 10 MHz），软件 NSS；I2C1 默认 PB6/PB7 与 K10 冲突，重映射 PB8/PB9（`__HAL_AFIO_REMAP_I2C1_ENABLE()`）；PA4–PA7 同时是 ADC1_IN4–7 但作按键输入，ADC 只选 PA0–PA3；PA11/PA12 为 USB DM/DP，USB 外设保持 Disabled。CubeMX 6.17 F1 默认：GPIO_Input 无上下拉、GPIO_Output 初始 Low / 速度 Low、I2C1 默认 100 kHz、DMA1_Channel1 默认开中断，均需手动修正。来源：F1 HAL 头文件、CubeMX 生成代码、原理图。
- **遥控器协议取舍**：首版只做摇杆控制 + 速度上限调节 + OLED 显示速度与 ToF + 急停；摇杆映射 `r_L = clamp(yt+xt+xr)`、`r_R = clamp(yt−xt−xr)`，目标 = round(比例 × Vmax)，默认 0.50 m/s、50 mm/s 步进、0–1800 mm/s；32 字节静态负载，上行 50 Hz 控制帧、下行遥测走 nRF24 ACK payload（`EN_ACK_PAY`、`W_ACK_PAYLOAD` / `R_RX_PAYLOAD`），CRC-16/CCITT-FALSE 覆盖字节 0–29，小端，速度 mm/s。来源：用户决定、nRF24L01+ 手册、车端 `nrf24.h` / `ctrl.h` / `tof.h`。
- **文档组织**：项目文档只写当前有效事实，过程与历史归 `progress.md` 与 git；根目录保留 README / CLAUDE 与三文件（`task_plan.md` / `findings.md` / `progress.md`）；`docs/遥控器方案.md` 为遥控器权威文档（硬件、CubeMX、功能与协议）；`docs/docx/md2docx.py` 按需从三篇硬件方案 md 生成 Word，`docs/docx/*.docx` 为生成物不入库。
