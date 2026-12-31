# 调研结论（findings）

> 外部结论与取舍依据只记于此，每条标注来源；项目文档只写最终结论。已被现行实现或文档取代的历史条目已删除，过程见 `progress.md` 与 git 历史。

## 硬件与 CubeMX 约束（STM32H7）

- **SPI123 内核时钟上限**：CubeMX 6.17 H7 设备库 `SPI123Freq_Value` Max：VOS0 200 MHz、VOS2 150 MHz、VOS3 100 MHz；SPI Prescaler 只分频 SCK，不改变内核时钟合法性；PLL1Q（480 MHz）不能作 SPI123 时钟源。来源：`D:\cubeMX\db\mcu\IP\RCC-STM32H7_rcc_v1_0_Modes.xml`。当前方案：PLL3P 60 MHz → SPI1 /2 = 30 MHz（屏）、SPI2 /8 = 7.5 MHz（IMU）、SPI3 /8 = 7.5 MHz（NRF24）。
- **H7 ADC 采样时间档位**：仅 1.5 / 2.5 / 8.5 / 16.5 / 32.5 / 64.5 / 387.5 / 810.5 cycles，无 47.5（G4 档位）；16 位模式要求 ≥ 8.5 周期且内核时钟 ≤ 50 MHz。来源：`Drivers/STM32H7xx_HAL_Driver/Inc/stm32h7xx_hal_adc.h`。当前 PLL2P = 40 MHz、64.5 cycles。
- **TIM1 Output Compare Preload**：H7 HAL `TIM_OC_InitTypeDef` 无 OCPreload 字段，CubeMX 无该选项；启动 PWM 前调用 `__HAL_TIM_ENABLE_OCxPRELOAD(&htim1, TIM_CHANNEL_x)`，更新占空比不出毛刺。来源：`stm32h7xx_hal_tim.h`。
- **CubeMX 自动时钟求解**：弹窗 `automatic clock issues solver` / `Resolve Clock Issues` 会重算 PLL M/N/P（曾把 480 MHz 改成 75 MHz）；出现时钟红色一律手动修正、弹窗选 No。来源：CubeMX 会话与 `.ioc` diff。
- **TIM6 中断内不能依赖 HAL 的 SysTick 超时**：TIM6 抢占优先级 0 高于 SysTick（HAL 默认 15），`HAL_GetTick()` 在 TIM6 中断内不推进。`em_track.c` 用有界自旋等 `ADC_FLAG_EOC`/`EOS` 并保持 ADC 使能；`imu963ra.c` 用 SPI2 寄存器有界轮询（`IMU963RA_SPI_SPIN_LIMIT`）；`nrf24.c` 改寄存器级 SPI 有界轮询（`NRF24_SPI_SPIN_LIMIT`，API 仍仅主循环）；`tof.c` 使用 HAL 阻塞接口与 `HAL_GetTick`/`HAL_Delay`，只在主循环调用。来源：H7 HAL `stm32h7xx_hal_adc.c`、`stm32h7xx_hal_spi.c`、`stm32h7xx_hal_conf.h`（TICK_INT_PRIORITY=15）。
- **内部 Flash 参数日志**：H750 用户 Flash 仅 1 个 128 KB 扇区（Sector 0）；自定义 scatter `four-wheel-drive_electromagnetic_car.sct` 将 IROM1 限 `0x08000000–0x0801BFFF`（112 KB），末尾 16 KB（`0x0801C000–0x0801FFFF`）留作 `app_params` 追加日志（512 槽 × 32 B：8 B 头 + 24 B 六 float；只编程不擦除）。单 bank 编程时不能从 Flash 取指，编程函数放 `.ramfunc`（AXI SRAM `0x24000000`）；重新下载固件会擦除整扇区（含日志）。W25Q64 QSPI 因 /CS=PB6、CLK=PB2、IO0–IO3=PD11/PD12/PD13/PE2 与 STBY/BL 编码器/按键冲突且主板已开板，不可用。来源：核心板原理图、H750 参考手册、Keil map。

## 参考实现与外部协议注记

- **逐飞驱动参考**（只读，GBK）：`zf_device_ips200pro.c` SPI Mode 0、无 MISO；`zf_device_imu963ra.c` SPI Mode 0。来源：`D:\project\NXP\RT1064_Library-master\SeekFree_RT1064_Opensource_Library\libraries\zf_device\`。
- **IPS200PRO 协议要点**：包头 8 字节 = command1、command2、CRC（关闭时为 0）、widget id、uint32 小端 length；复位时序低 5 ms / 高 20 ms；INT 为通讯就绪输出（高电平才可接收数据，本工程接 PB4，超时 300 ms）；读取类接口需 MISO（SPI1 1-LINE 无 MISO，不移植）；参考实现默认 GBK、16 号字，本工程设 UTF-8；`vsnprintf` 返回值已钳位并显式补零。来源：`zf_device_ips200pro.[ch]`。
- **参考工程结构**（`D:\project\Self-balancing-bicycle--Cygnus\g431-drive\code`）：扁平 `code/`，`headline.h` 聚合 HAL + 标准库 + 全部模块头，各 `.c` 仅 include `"headline.h"`；`app.c/h` 提供 `app_init()` / `app_main()`；`isr.c` 集中 HAL 回调；`uart.c` 与 `vofa.c` 分层。来源：参考工程 AGENTS.md、headline.h、uvprojx。
- **USART1 与 VOFA**：115200 8N1 下 8 通道 JustFloat 36 B/帧 @100 Hz = 3.6 KB/s（31% 带宽）；用中断 + TX 512 B 环形缓冲，不用 DMA（需改 CubeMX 且缓冲需避 DTCM、做 D-Cache 维护）；发送方向只发 JustFloat 帧，不回显文本。来源：带宽核算与 HAL 约束。
- **clangd**：`.clangd` / `compile_flags.txt` 由 `keil-clangd-setup` 从 `.uvprojx` 生成（Cortex-M7 + fpv5-d16 hard-float、3 宏、6 条 include 路径含 `code`），改宏或 include 路径后重跑；`headline.h` 每条 include 加 `// IWYU pragma: export`；两文件勿删。来源：keil-clangd-setup 执行结果。
- **课程参考实现**：`龙哥开源/测控二级项目/报告/测控二级项目.pdf`（G431 + EG2132 + MPU6050，HAL）；线圈几何、谐振电容与调理电路参数取自其报告，示例图复制到 `docs/图片/参考实现_*.png`。

## 器件与固件取舍依据

- **电机/车轮**：轮趣 MG310P20（7.4 V 额定、建议 7–13 V、1:20.409、GMR 500 线、不可堵转）；实测车模 + 电机 511 g，65 mm 轮 ×4 = 142 g（总 653 g），85 mm 轮 ×4 = 409 g（总 920 g）。65 mm 方案 20° 坡额定可支撑总重约 1.33 kg（μr ≈ 0.03），余量约 0.68 kg；85 mm 方案余量约 0.10 kg 且转动惯量约为 5 倍，弃用。3S（11.1–12.6 V）按 7.4 V 额定线性外推轮速（见整体方案 3.1）。本工程评估无堵转风险，不设软件堵转判断。来源：轮趣 MG310 参数表 / 商品页（2026-12-19 查证）、实测称重。
- **编码器与速度域**：GMR 500 ppr × 四倍频 × 1:20.409 = 40818 计数/车轮转；65 mm 轮周长 0.204 m，1 计数/5 ms ≈ 0.0010006 m/s；3S 空载 5 ms 增量约 2551–2895（85% 限幅 2168–2461），16 位计数器回绕周期约 113 ms，5 ms 读取安全。速度统一 m/s（float 不舍入），Flash version=4。来源：电机规格与编码器计数核算。
- **IMU963RA**：LSM6DSR 六轴（WHO_AM_I 0x6B，兼容 0x6C），不移植磁力计 / sensor hub 与 INT1；陀螺零偏为 `imu963ra.c` 编译期常量（静止采集均值 X=0.169706、Y=-0.310408、Z=-0.229547 dps），上电不做自动采样。来源：ST `lsm6dsr-pid` 寄存器头、逐飞 `zf_device_imu963ra.c`、桌面实测。
- **电磁与调理**：4 线圈方案 C 排布（中间左右向 ±22 mm 循迹 CH1/CH2 + 外侧前后向 ±65 mm 元素 CH0/CH3，轴线离地 70–80 mm；2026-12-26 按实物朝向更正），Φ14×40 mm 铁棒励磁，0.15 mm 线约 470 匝，LC 并联谐振 20 kHz；电机 PWM 16 kHz 与信号错开 4 kHz；调理采用逐飞 OPM4A V3.3 四通道运放模块（RS824XQ，3.3 V 供电；增益 1–101 可调、47 kΩ + 100 nF 低通 f_c ≈ 34 Hz）；主板 H17（1×6）与模块 P2 1:1，LC_3V3 滤波供电。来源：逐飞 OPM4A V3.3.1.0 原理图、主板 PCB 工程网表、参考报告。
- **F103 遥控器约束**：ADC 时钟上限 14 MHz → PCLK2 72 MHz /6 = 12 MHz；SPI2 挂 APB1 36 MHz /4 = 9 MHz（nRF24 ≤ 10 MHz），软件 NSS；I2C1 默认 PB6/PB7 与 K10 冲突，重映射 PB8/PB9；PA4–PA7 作按键输入，ADC 只选 PA0–PA3；PA11/PA12 为 USB DM/DP，USB 保持 Disabled。CubeMX 6.17 F1 默认：GPIO_Input 无上下拉、GPIO_Output 初始 Low / 速度 Low、I2C1 默认 100 kHz、DMA1_Channel1 默认开中断，均需手动修正。来源：F1 HAL 头文件、CubeMX 生成代码、原理图。
- **遥控器协议取舍**：摇杆控制 + 速度上限 + OLED 显示 + 急停；左摇杆极坐标混控 + 右摇杆 X 自转叠加，默认上限 0.50 m/s、50 mm/s 步进、0–1800 mm/s；32 字节静态负载，上行 50 Hz、下行遥测走 nRF24 ACK payload（延迟一帧约 20 ms），CRC-16/CCITT-FALSE 覆盖 0–29，小端，上行速度 mm/s、下行 float m/s（version 0x02）；模式控制用保留区：上行偏移 14 `mode_req`、下行偏移 21 `mode`（0 菜单/1 循迹/2 遥控/3 定距跟随，与 `AppMode` 一致）。来源：用户决定、nRF24L01+ 手册、车端 `nrf24.h` / `ctrl.h` / `tof.h`。
- **车端三模式与定距跟随（2026-12-25）**：用户确定三模式——循迹（主要模式，只能由车端菜单「开始运行」启动，运行期关屏且不接受遥控器命令）、遥控、定距跟随（ToF 位置环演示，命名由用户征求意见后定为「定距跟随」）；车端菜单只新增「模式选择」子页，车端停在菜单（IDLE）也响应遥控器模式请求；演示模式屏幕保持点亮显示运行页。
  - 设计依据：`AppMode` 数值与 `PROTO_MODE_*` 一致；`ctrl` 新增外部目标接口（`ctrl_set_external_target` 短临界区写目标，硬限幅 ±1.80 m/s，复用统一目标斜坡与四轮速度 PID）；模式切换先置 IDLE 零输出再 `ctrl_init()`；遥控模式安全门 300 ms 有效帧 + ARM=1 + ESTOP=0，定距跟随不依赖遥控帧（ESTOP=1 锁存、ESTOP=0 解除）；`tof_hold_update()` 用位置式 PID `pid_pos_calc` 实现 `v = kp·e_m − kd·v_实测`（`kd2` 测量值微分输入 `−v_实测`；死区外减去死区宽度连续起步，阻尼只减弱不反向）；ToF 缓存主循环临界区写、>200 ms 判无效，TIM6 只用缓存。
  - 验证：主机测试 `proto`（两端）与 `tof_hold` 全 PASS，两端 Keil 全量构建 0 Error / 0 Warning。来源：用户 2026-12-25 方案确认与指示、实现与测试。
- **遥控器固件实现与验证（2026-12-25 更新）**：`code/` 8 模块；OLED 128×64 页模式 1024 B 帧缓冲，5 行，ASCII 7×12 + 37 汉字 12×12 由 `tools/gen_font.py` 生成；主循环无中断时间片 10/20/100 ms，OLED 每 10 ms 发 1 页（约 3 ms/页 @400 kHz）；多层菜单（K11 开关、K1 上/K2 下/K3 确认/K4 返回，K5/K6 调速上限，K12 急停全页面有效）；模式请求重复发送至遥测匹配或 1.5 s 超时；NRF24 PTX `SETUP_RETR=0x03`、发前/发后清 FIFO、ACK payload 读取、超时 5 ms。
  - 失联判据取硬件 ACK 500 ms，遥测另判 500 ms 新鲜度；失联只清发送目标（显示与发送目标分离）；摇杆按每轴实测端点 `JOYSTICK_*_RAW_MIN/MAX` 归一化，死区仅中心 ±0.05。
  - 验证：主机测试全 PASS（CRC 标准值 0x29B1、9.4 示例帧逐字节一致），Keil 构建 0 Error / 0 Warning。来源：本次实现与测试、F1 HAL 源码、`remote-controller/tools/gen_font.py`。
- **文档组织**：项目文档只写当前有效事实，过程与历史归 `progress.md` 与 git；根目录保留 README / CLAUDE 与三文件（`task_plan.md` / `findings.md` / `progress.md`）；`docs/遥控器方案.md` 为遥控器权威文档；`docs/docx/md2docx.py` 按需从三篇硬件方案 md 生成 Word，`docs/docx/*.docx` 为生成物不入库。
- **VL53L3CX 测距行为与偏移（2026-12-27 桌面实测）**：25° FoV 光斑直径约 0.44 × 距离（10 cm ≈ 4.4 cm、20 cm ≈ 8.9 cm、30 cm ≈ 13.3 cm），目标未铺满视场时同时检测到目标与背景（cnt=2–3），`tof_read()` 取 `RangeStatus==0` 最近目标会在近目标无效时落到约 1 m 背景；用铺满视场的静止白色哑光卡后单目标数据平滑。手册 DS13204 Rev 9 精度以 10 cm 处 offset 校准为前提（白目标 25–90 mm ±10 mm、>110 mm ±2.5%），裸模块 5/10/15 cm 实测固定偏大约 +30 mm；`VL53L3CX_OffsetCalibration(140 mm)` 计算并写入器件 inner/outer offset 寄存器，但器件配置随 XSHUT 复位/掉电丢失，正式固件需装车重标后固化（软件常量或主机保存校准数据）。桌面直连时 PB10/PB11 为 DS12556 `FT_f`（5 V 耐受、I2C FM+），CubeMX 配 AF 开漏 No pull，模块侧 10 kΩ 上拉到 5 V，直连实测可用，但模块 VIN 仍必须 5 V。来源：VL53L3CX 数据手册、H750 DS12556 Rev 8、桌面测试日志。
- **H7 SPI3 + NRF24 时序根因（2026-12-27 桌面实测）**：核心板 PC10（SPI3_SCK）有 10 kΩ 上拉，H7 `HAL_SPI_TransmitReceive()` 每次传输结束经 `SPI_CloseTransfer()` 关闭 SPI（`SPE=0`），SCK 被拉高；原顺序先拉低 CSN 再由 HAL 使能/关闭 SPI，导致 CSN 低期间多出下降沿/上升沿，NRF24 读回移位错位（RF_CH=0x06、STATUS=0x1C 即 0x0E<<1）。7.5 MHz 与 0.94 MHz 结果相同排除信号完整性；`MasterKeepIOState=ENABLE` 仅使状态字节恢复 0x0E、数据仍为 0x7F；软件 bitbang（SCK 低→CSN 低→传输→CSN 高）读回 RF_CH=0x4C、STATUS=0x0E，证明模块与接线正常。`nrf24.c` 改为寄存器级 SPI 并严格按「使能 SPI（SCK 低）→ CSN 低 → 传输 → CSN 高 → 关 SPI」顺序后正常。来源：HAL 源码、桌面测试日志。
- **商家 NRF24 资料说明（2026-12-27）**：`D:\下载` 中《TTL转nRF24L01+使用说明》是串口转 NRF24 无线串口模块（波特率/AT 指令、32 字节中含长度字节、默认 2.4 GHz/2 Mbps/地址 0xFF×5），不是本项目 8 脚 SPI 模块；《客户单片机测试程序（直接控制nRF24L01+）》为 STC15 例程（地址 0xFF×5、RF_CH=0、2 Mbps、第 0 字节长度），与本项目 `CAR01`/CH76/1 Mbps/proto v2 不兼容，仅参考其 SPI 时序与寄存器初始化流程；Nordic 官方/中文手册可作芯片级参考（1.9–3.6 V 供电、SPI ≤10 MHz Mode 0、ACK payload）。来源：D:\下载 资料。
