# CLAUDE.md

本项目是测控二级项目（传感器与单片机应用综合实践）的电磁循迹四驱小车固件工程，同仓含配套遥控器工程 `remote-controller/`。本文件面向 AI 协作者，只放速查与工程约束；细节以 `docs/` 为单一事实源，不在此重复。

## 一、项目速览

| 项       | 值                                                                     |
| -------- | ---------------------------------------------------------------------- |
| 目标     | 四驱电磁循迹小车，跑 PVC 赛道（含圆环、坡道、直角弯）                   |
| 主控     | STM32H750VBT6 核心板（鹿小班 LXB750VB-P1，480 MHz，128 KB Flash / 1 MB RAM） |
| 库       | STM32CubeH7 HAL V1.13.1，CubeMX 6.17 生成工程；Keil MDK 5.33+           |
| 驱动     | TB6612 四路版（2 片 TB6612FNG，每路 1.2A 连续 / 3.2A 峰值）             |
| 电机     | 轮趣 MG310P20（7.4V 额定、1:20.409、GMR 500 线）×4，3S 供电，65 mm 轮；车模+电机 511 g + 轮 142 g = 653 g |
| 外设     | IMU963RA（SPI2，7.5 MHz）、IPS200PRO 2.0 寸协议屏（SPI1，30 MHz，INT=PB4）、NRF24L01+ 遥控接收（SPI3，7.5 MHz）、前置 JH-dT2510-I2C ToF（VL53L3CX，I2C2，400 kHz）、五向按键、USART1 调试串口 |
| 时钟     | SYSCLK 480 MHz（VOS0）；PLL2P 40 MHz → ADC；PLL3P 60 MHz → SPI123；TIM1/TIM6 时钟 240 MHz |
| 速度基线 | 3S 下 MG310P20 65 mm 轮：空载 2.55–2.90 m/s、额定 2.04–2.32 m/s（100% 占空比，85% 限幅约 ×0.85）；编码器 40818 计数/车轮转，1 计数/5 ms ≈ 0.0010006 m/s |

## 二、文档地图（单一事实源）

| 文档 | 权威内容 |
| --- | --- |
| `docs/二级项目整体方案规划.md` | 总方案：选型、电气预算、引脚权威定义（3.3）、控制策略（5）、参数表（5.5）、软件架构与调度（6）、实施计划（7）、风险（8） |
| `docs/软件配置方案.md` | CubeMX 逐外设配置参数、生成后检查、硬件到货实测方法（第 6 节） |
| `docs/主板设计方案.md` | 主板画板规范：引脚总表、电源树、模块接口、布局走线、评审清单 |
| `docs/电磁检测方案.md` | 电磁检测原理、线圈制作安装（方案 C 见 3.4）、系统扫描验收 |
| `docs/调理板设计方案.md` | 电磁调理（逐飞 OPM4A V3.3 模块）：电路参数、电源、H17 接口、逐级调试 |
| `docs/遥控器方案.md` | 遥控器硬件/CubeMX、摇杆映射、多层菜单、无线参数匹配、32 字节上下行帧格式（第 9 节）与示例帧 |
| `docs/任务书缺口清单.md` | 24 级任务书要求缺口与补齐方向 |
| `task_plan.md` / `findings.md` / `progress.md` | 跨会话计划与下一步、调研结论、阶段进度（过程记录） |

## 三、当前状态

- **固件**：车端 `code/` 18 个模块 + `code/vl53l3cx/`（ST ULD）已挂入 Keil；`app_init` / `app_main` 已接入 `main.c`；2026-12-27 构建 0 Error / 0 Warning（Code=77332 B、RO=1272 B、RW=60 B、ZI=16416 B；ROM ≈76.8 KB / 128 KB = 60.0%，占 112 KB IROM 68.6%；RAM ≈16.1 KB / 1 MB）。
- **已实现**：按键扫描、IPS200PRO 驱动与启动页、参数菜单与 Flash 追加日志（version=4）、USART1 + VOFA JustFloat 调试输出、IMU963RA 六轴、四路编码器真实速度 m/s、电磁四通道采样与方案 C 解算、TB6612 四路驱动、`ctrl` 控制层（四轮速度增量式 PID、双 PD 转向、直道/弯道/圆环元素状态机（直角弯不特殊处理）、电磁失效降速、三档物理加速度斜坡）、运行模式状态机（IDLE/TRACK/REMOTE/HOLD）、NRF24 PRX + ACK payload 遥测、ToF 接入与定距跟随位置环 `tof_hold`。
- **遥控器**：`remote-controller/`（STM32F103C8T6）首版固件完成，含 OLED 显示、多层菜单与模式请求、NRF24 PTX + ACK payload 读取；2026-12-26 全量构建 0 Error / 0 Warning（Code=32548 B、RO=4652 B、RW=12 B、ZI=3076 B，ROM ≈36.3 KB / 64 KB，RAM ≈3.0 KB / 20 KB）；协议与 CRC 主机测试对照 `docs/遥控器方案.md` 9.4 示例帧通过。
- **实测**：核心板桌面驱动通过（USART1 发送、IMU963RA 六轴与零偏、IPS200PRO INT→PB4 显示/参数菜单、encoder 单 FL 接口轮流 4 个编码器）；遥控器板实机验证 OLED、摇杆与按键交互（SWD 1 MHz）；ToF 模块桌面直连测试通过（初始化、多目标/单目标测距正常；裸模块 5/10/15 cm 读数固定偏大约 +30 mm，offset 校准方法验证可行，正式固件未固化偏移，装车后再标定）；NRF24 模块桌面直连测试通过（与遥控器 50 Hz 控制帧收发正常，遥控器须烧 v2 协议固件）。
- **硬件**：主板方案 A PCB 工程 `docs/ProPrj_二级项目转接板_2026-12-25.epro2` 已改版待打板；旧板 v0.37 已开板（屏可用 SPI1 驱动，无 NRF24/ToF 接口）。参数默认值中速度/转向增益/转向差速限幅为 0，装车标定与实车整定待做。

## 四、目录结构

```text
CLAUDE.md / README.md                      # AI 速查 / 新读者入口
task_plan.md / findings.md / progress.md   # 跨会话计划、调研结论、阶段进度
docs/                                      # 项目文档（见第二节）
├── ProPrj_二级项目转接板_2026-12-25.epro2  # 主板 PCB 工程（嘉立创 EDA Pro；Board1=主板方案 A）
├── docx/                                   # md2docx.py（硬件方案 Word 生成脚本）
├── 任务书/                                 # 24 级任务书与实施方案（只读参考）
├── 原理图和尺寸图/                         # 核心板/遥控器/运放模块原理图与尺寸图（外部资料，gitignore）
└── 图片/                                   # 模块接口截图、线圈安装图.svg（方案 C）
four-wheel-drive_electromagnetic_car/      # 车端 CubeMX 工程
├── four-wheel-drive_electromagnetic_car.ioc
├── .clangd / compile_flags.txt   # clangd 配置（keil-clangd-setup 生成，勿删）
├── Core/Src|Inc/           # CubeMX 生成代码（保持生成状态）
├── code/                   # 用户模块（headline.h 聚合；模块见第七节；vl53l3cx/ 为 ST VL53L3CX ULD）
├── Drivers/                # HAL 库（勿改）
└── MDK-ARM/                # Keil 工程 four-wheel-drive_electromagnetic_car.uvprojx
remote-controller/          # 遥控器 CubeMX 工程（STM32F103C8T6，独立板）
├── remote-controller.ioc / .clangd / compile_flags.txt
├── Core/Src|Inc/           # CubeMX 生成代码
├── code/                   # headline/oled_font/oled/key/joystick/proto/nrf24/app
├── tools/gen_font.py       # OLED 点阵字库生成脚本
├── Drivers/                # HAL 库与 CMSIS（勿改）
└── MDK-ARM/                # Keil 工程 remote-controller.uvprojx
龙哥开源/                   # 课程参考实现（gitignore）
```

## 五、构建与烧录

| 项       | 值                                                                                |
| -------- | --------------------------------------------------------------------------------- |
| 配置     | STM32CubeMX 6.17 打开 `.ioc`，改动后 GENERATE CODE                                 |
| 编辑器   | VS Code + clangd：使用工程根 `.clangd`、`compile_flags.txt`（由 `.uvprojx` 生成）；改宏或 include 路径后重跑 `keil-clangd-setup` |
| 车端构建 | 在项目根执行 `D:/keil5/UV4/UV4.exe -b "four-wheel-drive_electromagnetic_car/MDK-ARM/four-wheel-drive_electromagnetic_car.uvprojx" -j0 -o "D:/project/STM32/Level2Project-Electromagnetic_Line-following_4WD_Car/.tmp/keil_build.log"`（`-r` 全量重建；**编译验证一律走这条命令且必须带 `-j0`**；`-o` 用绝对路径；退出码 0 无错无警、1 仅警告、2 有错） |
| 遥控器构建 | 在项目根执行 `D:/keil5/UV4/UV4.exe -b "D:/project/STM32/Level2Project-Electromagnetic_Line-following_4WD_Car/remote-controller/MDK-ARM/remote-controller.uvprojx" -j0 -o "D:/project/STM32/Level2Project-Electromagnetic_Line-following_4WD_Car/.tmp/keil_build_remote.log"`（2026-12-26 全量 0 Error / 0 Warning） |
| 输出     | 车端 `four-wheel-drive_electromagnetic_car/MDK-ARM/four-wheel-drive_electromagnetic_car/four-wheel-drive_electromagnetic_car.hex`；遥控器 `remote-controller/MDK-ARM/remote-controller/remote-controller.hex` |
| 烧录     | DAP-Link（SWD）；车端经核心板 8 针烧录口（XTARK 无线 DAP 直插）；遥控器经 H1 4 针 SWD 口，CMSIS-DAP Max Clock **1 MHz**（10 MHz 实测读回非法 IDCODE） |
| 新增文件 | 放 `code/`，`.c` 只 include `headline.h`；在 Keil 工程 `code` 组添加、IncludePath 末尾追加 `../code`（车端 `vl53l3cx/` 另有 `../code/vl53l3cx`） |

**CubeMX 重新生成后必查 Keil 工程选项**：MicroLIB、调试器（DAP-Link）、下载算法、优化等级会被重置；车端自定义 scatter `.sct`（IROM `0x1C000`、`.ramfunc` 放 AXI SRAM）也需核对未被改回。

## 六、引脚分配（改代码前必读）

车端权威定义见 `docs/二级项目整体方案规划.md` 3.3 节（已按 DS12556 核对），此处为速查：

| 功能 | 引脚 |
| --- | --- |
| 编码器 FL（TIM5） / FR（TIM3） / BL（TIM4） / BR（TIM8） | PA0/PA1 / PA6/PA7 / PD12/PD13 / PC6/PC7 |
| 电机 PWM ×4（TIM1，16 kHz） | PE9/PE11/PE13/PE14 |
| 电机方向 ×8 / STBY | PD3–PD10 / PD11（两片 TB6612 并联） |
| 电磁 ADC ×4（ADC1） | PA2/PA3/PA4/PA5（INP14/15/18/19；方案 C：CH0 左外·前后向 PA2、CH1 左中·左右向 PA3、CH2 右中·左右向 PA4、CH3 右外·前后向 PA5） |
| IMU963RA（SPI2，7.5 MHz） | PB12(CS)/PB13(SCK)/PB14(MISO)/PB15(MOSI) |
| 调试串口 USART1（唯一，走核心板烧录口） | PA9(TX)/PA10(RX) |
| 五向按键 | PE2–PE5（上/下/左/右，输入上拉） |
| IPS200PRO 屏（SPI1 只发送，30 MHz） | PB3(SCK)/PB5(MOSI)/PE10(CS)/PE12(RST)/PB4(INT，GPIO 输入上拉，不使能 EXTI) |
| NRF24L01+ 遥控接收（SPI3，7.5 MHz） | PC10(SCK)/PC11(MISO)/PC12(MOSI)、PA15(CSN)、PB0(CE)、PC0(IRQ，未用) |
| 前置 ToF（I2C2，400 kHz） | PB10(SCL)/PB11(SDA)、PC1(GPIO1，未用)、PA8(XSHUT)；J8 6P：1=VIN(5V)/2=GND/3=SCL/4=SDA/5=GPIO1/6=XSHUT |
| W25Q64 /CS（不使用，保持高） / 蜂鸣器（本版不配置） | PB6（输出 High）/ PE8 预留未分配 |
| 5 ms 时基（200 Hz） | TIM6（内部；速度环 5 ms，转向环 10 ms） |

- H17（1×6）1–6 = PA2 / LC_3V3 / GND / PA3 / PA4 / PA5，接 OPM4A V3.3 模块 P2 1:1（OUT1 / VCC / GND / OUT2 / OUT3 / OUT4）；LC_3V3 = 3V3 经 R5 10 Ω + C14/C8 10 µF + L3 磁珠 + C15 100 nF。
- 编码器 3.3V 供电（PA7 仅 3.3V 耐受）；TB6612 每电机 1 路 PWM + 2 路方向 GPIO；PA13/PA14 走 SWD 不可占用，PA9/PA10 被烧录串口占用。
- 方案 A 约束：SPI3 的 PC10–PC12 与核心板 TF 卡座共线（TF 卡禁用、不插卡）；ToF 模块 SCL/SDA 为 5V 域，经主板 I2C 电平转换接 PB10/PB11，XSHUT/GPIO1 为 3.3V 域（模块内 10k 上拉，主板不加下拉）；NRF24 仅 3.3V 供电。
- 方案 C 线圈安装：中间（内侧）左右向一对 ±22 mm 做循迹（CH1/CH2）、外侧前后向一对 ±65 mm 做元素（CH0/CH3），4 个横躺、下端离地 50–60 mm、排中心在底板前端前 90–120 mm（`docs/图片/线圈安装图.svg`）。中间循迹对间距 44 mm，差比和单调区约 ±7.8 cm、最大 \|err\|≈0.28（h≈75 mm），阈值与转向增益须实车重标。装车后核对通道接线与朝向。
- 物理位置与朝向装车后核对：FL/FR/BL/BR 为板级逻辑通道名；车轮正方向与 IMU 轴/符号按实车标定（方向表 `motor.c`/`encoder.c`，左右归属与陀螺轴下标 `ctrl.c`）。

遥控器引脚（`remote-controller/`，原理图 `docs/原理图和尺寸图/遥控器原理图.pdf`）：

| 功能 | 引脚与配置 |
| --- | --- |
| 摇杆 ADC（LH/LV/RH/RV） | PA0–PA3 = ADC1_IN0–IN3；12 位，Scan + Continuous + 软件触发，4 Rank CH0–CH3，55.5 cycles；DMA1_Channel1 P2M 半字 Circular；ADC 时钟 12 MHz（/6） |
| 按键 K1–K12（低有效接 GND，内部上拉） | K1=PA6、K2=PA7、K3=PB0、K4=PB1、K5=PB2、K6=PB10、K7=PA11、K8=PA12、K9=PB5、K10=PB6、K11=PA4（左摇杆按下）、K12=PA5（右摇杆按下） |
| nRF24 CE / CSN / IRQ | CE=PB11（输出推挽，初始 Low）、CSN=PB12（输出推挽，初始 High）、IRQ=PA8（输入上拉，不使能 EXTI） |
| nRF24 SPI | SPI2：PB13=SCK、PB14=MISO、PB15=MOSI；Mode 0，8 bit，软件 NSS，/4 = 9 MHz（≤10 MHz），无 DMA/中断 |
| OLED（SSD1306） | I2C1 重映射 PB8=SCL / PB9=SDA（`__HAL_AFIO_REMAP_I2C1_ENABLE()`），400 kHz，7 位地址 0x3C（HAL 地址字节 0x78）；RES# 为硬件 RC 复位 |
| 时钟 / 系统 | HSE 8 MHz ×9 = 72 MHz；AHB 72 / APB1 36 / APB2 72；Flash latency 2；SYS Serial Wire + SysTick 1 ms；不使能任何外设中断（含 DMA1_Channel1） |
| 未接/未用 | PA9/PA10（无 UART）、PA15、PB3、PB4、PB7、PC13–PC15 未配置；无蜂鸣器 |

- AT2401C PA/LNA：RXEN 由 CE 经 R13 1 kΩ / R12 10 kΩ 分压驱动，TXEN 经 R10 1 kΩ 接 nRF24 VDD_PA/L2 节点；MCU 只控 CE（PB11）。

## 七、工程约定与模块速查

**模块速查**（车端 `code/`，接口细节与调度见 `docs/二级项目整体方案规划.md` 第 6 节）：

| 模块 | 职责与关键约束 |
| --- | --- |
| `app.c/.h` | 运行模式状态机（`AppMode`：IDLE=0/TRACK=1/REMOTE=2/HOLD=3，`volatile g_app_mode` 供 TIM6 分派）；`app_init`/`app_main`；`app_enter_mode`/`app_exit_to_menu` |
| `isr.c` | 中断回调集中：TIM6 5 ms（每拍 `encoder_update`；每 2 拍 `em_track_update` + 按模式 `ctrl_steer_update`/`app_hold_control_tick`；每拍 `ctrl_speed_update` 或 IDLE `motor_stop_all`）、USART1 TX 完成 |
| `imu963ra.c` | SPI2 六轴；陀螺零偏为文件顶部常量 `IMU963RA_GYRO_BIAS_X/Y/Z_DPS`（不自动采样）；SPI 读写为有界轮询，可在 TIM6 内调用 |
| `ips200pro.c` | SPI1 半双工只发送，30 MHz；每包前等 PB4 INT 高（300 ms 超时返回失败）；仅写接口 |
| `motor.c` | `motor_set_pwm(MotorId, int32_t)` 带符号 CCR 整数比较值，内部限幅 ±12750（85%）；`s_motor_dir[4]` 方向表 |
| `encoder.c` | `encoder_update()` / `encoder_get_delta()` / `encoder_get_speed_mps()`（m/s，不舍入）；`s_encoder_dir[4]` 方向表 |
| `em_track.c` | 10 ms 采样（5 轮去极值平均）；方案 C 解算：`err=(CH1−CH2)/track_sum`（中间左右向对）、`element_ratio=(CH0+CH3)/sum`（外侧前后向对）、`element_side=(CH0−CH3)/(CH0+CH3)`（有符号左右差，>0 左转）、`element_imbalance=|CH0−CH3|/(CH0+CH3)`（左右不平衡度，0=双侧十字、1=单侧口信号）、`norm[4]`、`sum`/`track_sum`/`element_sum`；`em_track_get_features()` 临界区快照；有效性 = 采样链路完整 && 幅值判据（默认 `sum<2000` 或任一通道 `≥65000` 判无效）；不用 DMA |
| `pid.c` | 位置式 PID（`pid_pos_calc(err, d_measure)`，积分限幅/输出限幅/积分死区/抗饱和）/ 增量式 PID / 双 PD |
| `ctrl.c` | 5 ms `ctrl_speed_update()`、10 ms `ctrl_steer_update()`（仅 TRACK）、元素状态机、`ctrl_step_base()` 三档斜坡、`ctrl_set_external_target()`（硬限幅 ±1.80 m/s）、`ctrl_get_debug()`；`s_wheel_side[4]` 左右归属 |
| `app_params.c/.h` | `g_app_params` 唯一参数表，全字段默认值在 `app_params.c` 顶部 `APP_DEFAULT_*`；Flash 末尾 16 KB 追加日志（512 槽 × 32 B，version=4），只持久化两速度 + 转向 4 增益（菜单可调）；其余参数只改默认值重编译 |
| `key.c` | 五向按键状态机（10 ms 周期；键值 0 上/1 下/2 左/3 右；仅菜单/IDLE 消费） |
| `screen.c` | 启动页、阻塞菜单（主菜单 6 项：开始运行/模式选择/速度参数/转向环参数/传感器数据/系统·保存；模式选择子页：遥控模式/定距跟随/返回）、演示运行页（10 Hz）；`screen_menu()` 返回 `AppMode`；屏幕失败 `Error_Handler()` |
| `uart.c` | USART1 115200 8N1 中断 + 环形缓冲（TX 512 B）只发送；空间不足整帧丢弃 |
| `vofa.c` | JustFloat 8 通道 @100 Hz（运行态发送）：CH0–CH3 `norm[0..3]`（0 左外·前后向、1 左中·左右向、2 右中·左右向、3 右外·前后向；元素占比 = norm[0]+norm[3]）、CH4 `err`、CH5 `gyro_z_dps`、CH6 元素、CH7 元素累计转角 |
| `nrf24.c` | PRX（SPI3 7.5 MHz）：`nrf24_init()`/`data_ready()`/`read_payload()`/`flush_rx()`/`is_ready()`/`load_ack_payload()`；SPI 为寄存器级有界轮询，先使能 SPI（SCK 拉低）再拉低 CSN、完成先拉高 CSN 再关 SPI，仅主循环/菜单调用，不得进 TIM6 |
| `tof.c` + `vl53l3cx/` | I2C2 ToF（VL53L3CX ULD）：`tof_init()`/`tof_read()`/`tof_is_ready()`；HAL 阻塞接口，仅主循环调用，不得进 TIM6 |
| `proto.c/.h` | 32 字节帧编解码 + CRC-16/CCITT-FALSE |
| `tof_hold.c/.h` | 定距跟随位置环：`tof_hold_init()` 载入 `hold_*` 并复位；`tof_hold_update(valid, distance_mm, speed_mps)` 用位置式 PID `pid_pos_calc` 算车体速度目标（m/s） |

**跨模块约定**：

- **速度量纲**：所有速度用真实速度 m/s（float，计算不舍入）；菜单 0.01 m/s 步进、两位小数、下限 0 不设上限；速度 PID 输出为 PWM 占空比比例（默认限幅 ±0.85），乘 PWM 周期 15000 取整为 int32_t PWM 比较值 ±12750 送 `motor_set_pwm()`。
- **方向与归属标定**：仅改 `motor.c` 的 `s_motor_dir[4]`、`encoder.c` 的 `s_encoder_dir[4]`、`ctrl.c` 的 `s_wheel_side[4]`；驱动内部生效，控制层不处理方向。
- **目标斜坡**：三模式共用一组左右目标与 `ctrl_speed_update()`；`ctrl_step_base()` 按物理加速度步进——起步 1.0 m/s²（0.005 m/s/拍）、运行加速 2.05 m/s²（0.01025）、减速/过零换向 5.14 m/s²（0.0257），到位钳住；进入模式时 `s_launching` 置位。TRACK 基础目标由元素状态机写入（直道 `cruise_speed_mps`、弯道/圆环 `turn_speed_mps`、失效 0）并即时叠加转向差速 Δv（不变斜坡）；REMOTE/HOLD 经 `ctrl_set_external_target()` 写左右目标，Δv=0。不设软件堵转判断。
- **元素状态机**（`ctrl.c`，10 ms；默认值在 `APP_DEFAULT_*`，待实车标定）：`TRACK_STRAIGHT`(0) / `TRACK_CURVE`(1) / `TRACK_ROUNDABOUT`(2)；**直角弯不做特殊处理**（仅由 `|err|` 双 PD 循迹）。直道/弯道按 `|err|` 迟滞（0.15 进 / 0.10 出，连续 5 拍）。圆环按常见多阶段方案（10 ms 里程由四轮平均速度积分）：单侧口信号（`element_ratio ≥ 0.30` 且 `element_imbalance ≥ 0.50`，十字两侧均衡不触发）连续 5 拍上升沿产生一次事件，`element_ratio < 0.15` 或不再单侧连续 5 拍后重新武装；**首口仅记录切点里程不改变速度/转向**；首口后行驶 `roundabout_entry_arm_dist_m`（0.20 m）且 ≤ `roundabout_entry_timeout_dist_m`（0.60 m）内出现第二个口信号才判入环，进入 `TRACK_ROUNDABOUT` 并按 `element_side` 符号锁存方向（+1 左/−1 右）；入环阶段累计转角 < `roundabout_entry_angle_deg`（60°）对转向侧 CH1/CH2 归一化电感值乘 `element_entry_weight`（1.80）再算 `err=(L−R)/(L+R)`，环内与出环阶段不加权（普通双 PD）；入环后里程 ≥ `roundabout_exit_arm_dist_m`（0.50 m）才接受出环口事件，或无口事件时累计转角 ≥ `roundabout_exit_deg`（330°）且 `|err|≤0.10` 连续 5 拍出环；出环保持 `roundabout_exit_hold_dist_m`（0.30 m）后回 `TRACK_STRAIGHT`。累计转角限幅 ±`element_angle_limit_deg`（450°）。四路电磁总幅值低于 `em_sum_min`（无信号，丢线）连续 50 拍（`em_invalid_stop_ticks`，500 ms）后停车：基础目标 0、Δv 清零、双 PD 复位，信号恢复后恢复当前元素速度；IMU 读失败按角速度 0 继续，不阻塞转向。`err` 单调不反号、无方向锁定。坡道识别与自动停车延后。
- **运行模式**：IDLE 阻塞在 `screen_menu()`；「开始运行」唯一进入 TRACK；「模式选择」子页进入 REMOTE/HOLD 演示模式；菜单与运行中均响应遥控器 `mode_req`（1 遥控/2 定距跟随/3 退出；TRACK 忽略全部遥控命令，无软退出，需复位/断电）。TRACK 关背光、不刷新屏幕、不转发遥控命令；REMOTE 安全门：300 ms 内有效帧且 ARM=1、ESTOP=0 才输出目标（按 `speed_limit_mm_s` 与 ±1.80 m/s 限幅），否则目标 0 斜坡减速；HOLD 不依赖遥控帧，ESTOP=1 锁存零目标、ESTOP=0 解除。IDLE/切换瞬间 TIM6 每拍 `motor_stop_all()`。每次进入模式统一 `app_enter_mode()` → `ctrl_init()` 重载参数并复位状态。
- **发车**：选开始运行（TRACK）→ `screen_mode_enter()` 关背光 → `HAL_Delay(1000)`（期间 IDLE、PWM 0）→ `ctrl_init()` 放行，目标从 0 按三档斜坡上升。
- **屏幕与串口**：屏幕为发车必需外设（上电启动页 → 阻塞菜单；菜单内发送/创建失败进 `Error_Handler()`）；背光 IDLE 100、TRACK 0、REMOTE/HOLD 100；页面/标签只创建一次并复用，进入菜单先快照按键位图。串口只发 JustFloat 帧（不接收命令、不混文本/日志）；VOFA 仅在运行态发送。
- **无线参数与协议**（`proto.[ch]`，与 `docs/遥控器方案.md` 第 9 节一致）：
  - 帧：32 字节，magic 0x52 / version 0x02 / type 0x01 控制、0x02 遥测，CRC-16/CCITT-FALSE 覆盖字节 0–29，小端。
  - 上行：flags（bit0 ARM / bit1 ESTOP）、6–7 速度上限 mm/s、8–9 左 / 10–11 右目标 mm/s、偏移 14 `mode_req`。
  - 下行：status（bit0 TOF_VALID / bit1 STOPPED / bit2 REMOTE_ACTIVE / bit3 TOF_READY）、6–9 左 / 10–13 右 / 14–17 平均速度 float m/s、18–19 ToF 距离（无效 0xFFFF）、20 目标数、偏移 21 `mode`（与 `AppMode` 数值一致）。
  - NRF24：`RF_CH=76`、1 Mbps / 0 dBm、地址 "CAR01"（`{0x43,0x41,0x52,0x30,0x31}`）、32 B 静态负载、2 B CRC、自动应答 + `EN_ACK_PAY`；遥测走 `nrf24_load_ack_payload()`（延迟一帧约 20 ms）。锚点：`docs/遥控器方案.md` 第 5、9 节。
- **遥控/定距跟随**：主循环每 10 ms `app_radio_retry()`/`app_radio_poll()`/`app_tof_poll()`；`nrf24_init()`、`tof_init()` 失败不阻塞（NRF24 每 1 s 重试；ToF 仅 HOLD 模式每 1 s 重试）；ToF 缓存仅在菜单与 REMOTE/HOLD 轮询（临界区写，>200 ms 判无效），进入 TRACK 清缓存、循迹期间不轮询（遥测 ToF 报无效）；HOLD 的 `app_hold_control_tick()` 用缓存距离与四轮平均速度调用 `tof_hold_update()`（位置式 PID `pid_pos_calc`；默认：目标 150 mm、死区 ±10 mm、kp 1.0、kd 0.2、限幅 0.30 m/s；死区内 0 并复位 PID，远→前进/近→后退，阻尼只减弱不反向），写入左右同速外部目标；ToF 未就绪/无目标零目标；`app_init` 与进入 HOLD 时调 `tof_hold_init()`。
- **中断约束**：TIM6 抢占优先级 0 高于 SysTick 15，`HAL_GetTick()` 在 TIM6 内不推进——TIM6 内不得调用依赖 SysTick 超时的 HAL 阻塞接口。ADC 用有界自旋等 EOC/EOS、IMU 用有界自旋（`IMU963RA_SPI_SPIN_LIMIT`）；`nrf24.c` 为寄存器级有界轮询（`NRF24_SPI_SPIN_LIMIT`）但 API 仍仅主循环/菜单调用；`tof.c` 用 HAL 阻塞接口（I2C 超时 100 ms）与 `HAL_Delay`/`HAL_GetTick`，只在主循环调用。中断回调统一在用户模块实现，`stm32h7xx_it.c` 保持生成状态。
- **参数**：菜单/Flash 只涉及 6 项（两速度 + 转向 KP/KP2/KD/KD2）；速度环全部参数、转向 `err_limit/out_limit/dead`、定距跟随 `hold_*`、元素阈值、电磁幅值阈值与失效拍数不进菜单/Flash，只改 `app_params.c` 的 `APP_DEFAULT_*`（字段/默认值/单位见 `docs/二级项目整体方案规划.md` 5.5）。Flash word 编程函数在 `.ramfunc`（AXI SRAM）；重新下载固件会擦除整个 128 KB Sector 0（含参数日志）。
- **遥控器固件**（`remote-controller/code/`，细节见 `docs/遥控器方案.md` 第 6–8、12 节）：
  - 结构：8 个模块（`headline`/`oled_font`/`oled`/`key`/`joystick`/`proto`/`nrf24`/`app`）；主循环无中断、`HAL_GetTick` 时间片 10 ms（按键/摇杆/菜单/目标/外设重试/OLED 发 1 页）、20 ms（组帧 + NRF24 PTX 发送 + ACK 遥测解析，50 Hz）、100 ms（重建界面或菜单，10 Hz）；OLED 1024 B 页缓冲，5 行（y=0/13/26/39/52），ASCII 7×12 + 39 汉字 12×12（`tools/gen_font.py` 生成）。
  - 摇杆：左 Y 油门、左 X 转向（极坐标混控：圆形限幅，斜推外轮保持、内轮 ×(1−|xt|) 不反转，横向剩余原地转）、右 X 原地自转叠加；死区仅中心 ±0.05，`JOYSTICK_SIGN_*` 与 `JOYSTICK_*_RAW_MIN/MAX` 待装板标定；目标 = 比例 × 速度上限（默认 0.50 m/s，K5/K6 ±50 mm/s，0–1800 mm/s）。
  - 按键与模式：K11 开关多层菜单（主菜单「模式选择/速度上限/返回驾驶」，模式子页「遥控模式/定距跟随/退出回菜单/返回」，菜单内 K1 上/K2 下/K3 确认/K4 返回），K12 急停锁存/解除（全页面有效）；确认模式后持续发 `mode_req`（1 遥控/2 定距跟随/3 退出回菜单）至遥测 `mode` 匹配（退出后为 IDLE=0）或 1.5 s 超时显示「切换失败」。
  - 安全与显示：发送目标在 ARM=0、ESTOP=1、失联（500 ms 无 TX_DS）、菜单打开或模式切换请求中强制 0；上电/急停解除/退出菜单/模式切换后须摇杆回中重新使能；OLED 运行页 5 行（车端模式+状态 / 上限 / 目标 / 实际速度 / ToF）。

## 八、编码与工程陷阱（H7 专属）

1. **DMA 不能访问 DTCM**：DMA 缓冲必须放 AXI SRAM（0x24000000）或 D2 域 SRAM，不能用栈上数组。
2. **D-Cache 一致性**：D-Cache 已启用，DMA 缓冲需 `SCB_CleanInvalidateDCache_by_Addr` 或 MPU non-cacheable 区域。
3. **ADC 时钟与采样档位**：16 位模式内核时钟 ≤50 MHz（当前 PLL2P 40 MHz）；H7 只有 1.5/2.5/8.5/16.5/32.5/64.5/387.5/810.5 cycles，**无 47.5**；当前四路 64.5 cycles，校准 `ADC_CALIB_OFFSET_LINEARITY`。
4. **SPI123 内核时钟 ≤200 MHz（VOS0）**：不能用 PLL1Q（480 MHz）作 SPI123 源；当前 PLL3P 60 MHz（M=5/N=48/P=4）：SPI1 /2=30 MHz、SPI2 /8=7.5 MHz、SPI3 /8=7.5 MHz。
5. **CubeMX 时钟自动求解会改坏时钟**：出现 "Resolve Clock Issues" 一律手动修正并选 No。
6. **TIM1 CCR 预装载**：H7 HAL 无 OCPreload 字段，启动 PWM 前调用 `__HAL_TIM_ENABLE_OCxPRELOAD(&htim1, TIM_CHANNEL_1..4)`；PWM 16 kHz（TIM1 ARR=14999、PSC=0）。
7. **CubeMX 重新生成会重置 Keil 工程选项**（MicroLIB、调试器、优化等级）与 scatter 配置，每次生成后检查。
8. **128 KB Flash 预算**：IROM1 限 `0x08000000` 起 `0x1C000`（112 KB），末尾 16 KB（`0x0801C000–0x0801FFFF`）留作参数追加日志；`.ramfunc` 放 AXI SRAM；-Os、MicroLIB、避免浮点 printf；大块数据放外部 QSPI。
9. **C 规范**：C99、`stdint.h` 固定宽度类型、禁止 `malloc`、命名小写下划线、项目代码（含工具脚本；CubeMX/HAL 生成代码除外）不使用三目运算符（详细规则见 `~/.claude/rules/c-embedded.md`，读写 .c/.h 时自动注入）。
10. **git**：本地仓库无远程；提交信息 `<类型>: <中文描述>`，不写 AI 署名。
11. **TIM6 中断内不能依赖 SysTick 超时**（见第七节「中断约束」）。
12. **H7 HAL SPI 阻塞接口与 SCK 上拉**：`HAL_SPI_TransmitReceive()` 每次传输结束会关闭 SPI（`SPE=0`），而核心板 PC10 有 10 kΩ 板载上拉，空闲 SCK 被拉高；若先拉低 CSN 再由 HAL 使能/关闭 SPI，SCK 会在 CSN 为低期间多出边沿，NRF24 等按边沿移位的从机读回错位。`nrf24.c` 改用寄存器级 SPI 并严格按「使能 SPI（SCK 低）→ CSN 低 → 传输 → CSN 高 → 关 SPI」顺序（`imu963ra.c` 同为寄存器级有界轮询）。

## 九、待确认项

详细清单见 `task_plan.md`「下一步」与 `docs/二级项目整体方案规划.md` 第 9 节；速查：

1. **实车标定与整定**：速度/转向增益默认 0，按实车整定巡航/弯道速度与 m/s 域 PID/双 PD 增益；方向/左右表、线圈通道与朝向、`element_*`/`curve_err_*`/幅值阈值、`hold_*` 实车标定（阈值改 `app_params.c` 的 `APP_DEFAULT_*`）；ToF 裸模块约 +30 mm 固定偏移需装车后在 10–20 cm 重新标定并固化补偿。
2. **编码器/机械核对**：GMR 500 线模块须 3.3V 兼容、PH2.0 6P 线序实测；手动转一圈核对 40818 计数与方向；MG310 用 25 mm 支架与 3 mm D 型轮毂，复核离地间隙与线圈高度。
3. **新板与整机实测**：ToF / NRF24 单模块已桌面直连测试通过；方案 A 新板打板后按 `docs/软件配置方案.md` 第 6 节复核 J8 电平转换/5 V 供电与 J7 收发（含 ACK payload 遥测与遥控器 OLED 显示），测 ToF 10/20/30 cm 静态精度并固化偏移补偿（软件常量），并联调三模式（模式请求、演示运行页、急停、定距跟随）。
4. **遥控器**：摇杆符号与端点标定（`JOYSTICK_SIGN_*`、`JOYSTICK_*_RAW_MIN/MAX`）、按键丝印核对、OLED 方向核对、菜单/模式请求实机验证、与车端整机联调（控制帧收发已桌面验证，遥控器须烧协议 v2 固件）。
5. **外部待定**：3S 电池采购规格、电磁线圈来源（自绕/成品）、课程任务书口径（见 `docs/任务书缺口清单.md` 第 5 节）。

**已确认范围（不改口径）**：菜单/IDLE 使用屏幕与按键；循迹运行期关屏且不接受遥控器命令（无软退出）；串口只调试发送；遥控/定距跟随运行期屏幕点亮显示运行页、不消费按键；速度环/转向限幅/`hold_*`/元素阈值/幅值阈值不进菜单；坡道识别与处理、自动停车、接近开关驱动延后；ToF 仅用于定距跟随与演示页/遥测显示，不参与循迹。

## 参考

- 数据手册：STM32H750xB DS12556 Rev 8；HAL：STM32CubeH7 V1.13.1（`Drivers/STM32H7xx_HAL_Driver`）
- 课程参考实现：`龙哥开源/测控二级项目/报告/测控二级项目.pdf`（G431 + EG2132 + HAL）
- 逐飞驱动移植参考（只读，GBK 编码，勿直接复制文件）：`D:\project\NXP\RT1064_Library-master\SeekFree_RT1064_Opensource_Library\libraries\zf_device\` 的 `zf_device_imu963ra.[ch]` 与 `zf_device_ips200pro.[ch]`
