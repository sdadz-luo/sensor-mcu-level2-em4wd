# CLAUDE.md

本项目是测控二级项目（传感器与单片机应用综合实践）的电磁循迹四驱小车固件工程。本文件面向 AI 协作者：动手前先读这里，再按需读 `docs/二级项目整体方案规划.md`。

## 一、项目速览

| 项       | 值                                                                     |
| -------- | ---------------------------------------------------------------------- |
| 目标     | 四驱电磁循迹小车，跑 PVC 赛道（含圆环、坡道、直角弯）                   |
| 主控     | STM32H750VBT6 核心板（鹿小班 LXB750VB-P1，480 MHz，128 KB Flash / 1 MB RAM）  |
| 库       | STM32CubeH7 HAL V1.13.1，CubeMX 6.17 生成工程                           |
| 驱动     | TB6612 四路版（2 片 TB6612FNG，每路 1.2A 连续 / 3.2A 峰值）             |
| 电机     | 轮趣科技 MG310P20 7.4V 1:20.409 + GMR 500 线编码器 ×4（3S 供电；GMR 电平须核对 3.3V 兼容；轮径 65 mm：车模+电机 511 g + 65 mm 轮 142 g = 653 g） |
| 外设     | IMU963RA（SPI2，7.5 MHz）、逐飞 IPS200PRO 2.0 寸协议屏（SPI1，30 MHz，INT 接 PB4）、NRF24L01+ 遥控接收（SPI3，7.5 MHz）、前置 JH-dT2510-I2C ToF（VL53L3CX，I2C2，400 kHz）、五向按键、USART1 调试串口 |
| 时钟     | SYSCLK 480 MHz（VOS0）；PLL2P 40 MHz → ADC；PLL3P 60 MHz → SPI123；TIM1/TIM6 定时器时钟 240 MHz |
| 速度基线 | MG310P20 7.4V 额定（500/400 rpm）按 3S 11.1–12.6V 外推：空载 750–851 rpm、额定 600–681 rpm；65 mm 轮空载 2.55–2.90 m/s、额定 2.04–2.32 m/s（100% 占空比；85% 限幅约 ×0.85，额定 1.73–1.97 m/s）；车重 653 g（未含电池/电路），20° 坡额定可支撑总重约 1.33 kg（余量约 0.68 kg） |

**当前状态**：

- CubeMX 外设配置按方案 A 完成（屏 SPI1、NRF24 SPI3、ToF I2C2）；`code/` 18 个用户模块 + `code/vl53l3cx/`（ST VL53L3CX ULD）已挂入 Keil 并编译通过，`app_init` / `app_main` 已接入 `main.c`；TIM6 5 ms 节拍调度（`isr.c`），主循环时间片调度（按键/无线 10 ms、ToF 仅菜单与遥控/定距跟随 10 ms、串口调试 100 Hz、演示模式屏幕 10 Hz）。
- 已实现：按键扫描、IPS200PRO 协议屏驱动与启动页、USART1 中断环形缓冲调试发送与 VOFA+ JustFloat 波形（只发送，不接收命令）、IMU963RA 六轴驱动（陀螺零偏为 `imu963ra.c` 手动标定常量）、四路编码器计数与真实速度换算驱动（MG310P20 GMR 500 线，40818 计数/车轮转，65 mm 轮，输出 m/s；方向表 `encoder.c`）、电磁四通道采样、方案 C 线圈解算与特征（`em_track`：左右向一对 CH0/CH3 循迹差比和 `err`、前后向一对 CH1/CH2 元素对占比 `element_ratio`、四路归一化 `norm`、总幅值 `sum`、`track_sum`/`element_sum`；幅值有效性判据阈值取自 `g_app_params.em_*`，默认值在 `app_params.c` 的 `APP_DEFAULT_*`、待实车标定）、TB6612 四路电机驱动（方向表 `motor.c`）、参数菜单（上电必停在菜单；主菜单含模式选择子页：遥控模式 / 定距跟随）、运行模式状态机（IDLE/TRACK/REMOTE/HOLD）、内部 Flash 追加日志保存、`ctrl` 控制层（四轮速度增量式 PID（m/s）、双PD 转向（Δv m/s 不舍入）、直道/弯道/直角弯/圆环元素状态机（直道/弯道按 `|err|` 迟滞，元素对占比触发直角弯/圆环候选，含陀螺累计转角；`err` 单调不反号、无方向锁定；阈值/拍数/角度取自 `g_app_params`、默认值在 `app_params.c`，待实车标定）、电磁失效降速、基础速度三档物理加速度步进缓启动 1.0/2.05/5.14 m/s²；左右归属表 `ctrl.c`；三模式共用统一目标斜坡与 5 ms 速度环（`ctrl_speed_update()`，`ctrl_step_base()` 支持正负目标与过零换向），`ctrl_set_external_target` 供遥控与定距跟随写入左右目标（硬限幅 ±1.80 m/s））、NRF24L01+ PRX 接收 + ACK payload 遥测（`nrf24_load_ack_payload`）、前置 ToF 接入与定距跟随位置环（`tof_hold`，目标 150 mm、死区 ±10 mm、限幅 ±0.30 m/s、`v=kp·e_m−kd·v_实测` 参数在 `app_params.c` 默认值）。
- 车端 `nrf24`/`tof` 已接入 `app.c`：`app_init` 初始化失败不阻塞（NRF24 主循环/菜单每 1 s 重试，ToF 定距跟随模式每 1 s 重试）；主循环/菜单每 10 ms 轮询无线帧；ToF 缓存仅在菜单与遥控/定距跟随模式轮询，循迹期间不轮询（进入循迹清缓存，遥测 ToF 报无效）；协议 32 字节帧（`proto.[ch]`，CRC-16/CCITT-FALSE，version 0x02）上行偏移 14 `mode_req`（0 无/1 遥控/2 定距跟随/3 退出回菜单）、下行偏移 21 `mode`（0 菜单/1 循迹/2 遥控/3 定距跟随），下行遥测速度字段为 float m/s。遥控模式要求 300 ms 内有效帧且 ARM=1、ESTOP=0，否则左右目标强制 0；定距跟随不依赖遥控帧，收到 ESTOP=1 锁存零目标、收到 ESTOP=0 解除；循迹模式忽略遥控器全部命令（仅回报遥测）。
- 屏幕为发车必需外设（上电显示启动页后进入阻塞菜单，菜单内屏幕发送/创建失败进 Error_Handler）；屏 INT 接 PB4（GPIO 输入上拉，驱动每包前等待 INT 高，超时返回失败）；参数菜单中仅可调两速度与转向 4 增益；`g_app_params` 默认速度/转向增益/转向差速限幅当前为 0，元素阈值、电磁幅值判据、定距跟随 `hold_*` 等不进菜单/Flash（默认值见 `app_params.c` 顶部 `APP_DEFAULT_*`），装车标定与实车整定待做。
- 范围约定：屏幕与按键只在菜单/IDLE 态消费按键；循迹运行期关屏（背光 0）且不接受遥控器命令（无软退出，需复位/断电）；串口只用于调试发送（VOFA 波形）、不接收命令；遥控/定距跟随运行期屏幕保持点亮并显示演示模式运行页（10 Hz），不消费按键；速度环参数、转向限幅/死区、定距跟随 `hold_*`、元素识别阈值与电磁幅值有效性阈值不进菜单/Flash，只改 `app_params.c` 默认值；圆环/直角弯识别与直道/弯道分级已实现（初值待实车标定）；坡道识别与处理、自动停车、接近开关驱动延后；ToF 仅用于定距跟随位置环与演示页/遥测显示，不参与循迹。
- 构建：2026-12-26 0 Error / 0 Warning，Code=77284 B、RO=1280 B、RW=60 B、ZI=16320 B（ROM ≈76.8 KB / 128 KB = 60.0%，占 112 KB IROM 68.6%；RAM ≈16.0 KB / 1 MB；`nrf24`/`tof`/`vl53l3cx` 已接入并计入）。核心板桌面驱动实测通过（USART1 发送、IMU963RA 六轴与零偏、IPS200PRO INT→PB4 显示/参数菜单、encoder 单 FL 接口轮流 4 个编码器）。
- 主板：新板（方案 A）PCB 工程 `docs/ProPrj_二级项目转接板_2026-12-25.epro2`（嘉立创 EDA Pro；Board1=主板，Board2=旧自绘调理板已弃用）已完成改版待打板与整机实测；电磁调理采用逐飞 OPM4A V3.3 模块（H17 1×6 与模块 P2 1:1：PA2 / LC_3V3 / GND / PA3 / PA4 / PA5，VCC=LC_3V3 3.3 V）；旧板 v0.37 已开板（屏在同一组 PB3/PB5 引脚，可用 SPI1 驱动；无 NRF24/ToF 接口）。

**单一事实源**：硬件选型、电气预算、控制策略、实施计划以 `docs/二级项目整体方案规划.md` 为准；电磁检测与线圈（原理、线圈制作安装、系统验收）以 `docs/电磁检测方案.md` 为准；电磁调理（OPM4A V3.3 模块电路、电源、H17 接口、逐级调试）以 `docs/调理板设计方案.md` 为准；主板画板规范以 `docs/主板设计方案.md` 为准；CubeMX 逐外设配置与实测方法以 `docs/软件配置方案.md` 为准；遥控器（硬件引脚、CubeMX 配置、无线参数匹配、首版功能与无线数据包格式）以 `docs/遥控器方案.md` 为准。本文件只放 AI 协作必需的速查信息，不重复细节。

## 二、目录结构

```text
CLAUDE.md / README.md                      # 工程入口与 AI 速查
task_plan.md / findings.md / progress.md   # 跨会话计划、调研结论、阶段进度
docs/                                      # 项目文档
├── ProPrj_二级项目转接板_2026-12-25.epro2  # 主板（转接板）PCB 工程（嘉立创 EDA Pro：Board1=主板方案 A，Board2=旧自绘调理板已弃用）
├── 二级项目整体方案规划.md                 # 总体方案（权威文档）
├── 电磁检测方案.md                         # 电磁检测专项：原理/线圈制作/系统验收
├── 调理板设计方案.md                       # 电磁调理专项：OPM4A V3.3 模块/电源/接口/调试
├── 主板设计方案.md                         # 主板画板规范：引脚总表/电源树/模块接口/评审清单
├── 软件配置方案.md                         # CubeMX 逐外设配置参数、验证步骤与实测方法
├── 遥控器方案.md                           # 遥控器硬件/CubeMX 配置、首版功能、摇杆映射与无线协议
├── 任务书缺口清单.md                       # 24 级任务书要求缺口与补齐方向
├── docx/                                   # md2docx.py（硬件方案 Word 生成脚本，按需运行输出到本目录）
├── 任务书/                                 # 24 级任务书与实施方案（只读参考）
├── 原理图和尺寸图/                         # 核心板原理图/机械尺寸/实物图、遥控器原理图、电磁运放模块原理图、底板尺寸图（外部资料，gitignore）
└── 图片/                                   # 模块接口截图（TB6612 / IPS200PRO / IMU963RA / ToF / NRF24L01+）、线圈安装图.svg（方案 C）
four-wheel-drive_electromagnetic_car/      # CubeMX 工程
├── four-wheel-drive_electromagnetic_car.ioc   # CubeMX 配置（引脚/时钟/外设）
├── .clangd / compile_flags.txt   # VS Code clangd 配置（由 uvprojx 经 keil-clangd-setup 生成，勿删）
├── Core/Src|Inc/           # CubeMX 生成代码（保持生成状态）
├── code/                   # 用户模块（headline.h 聚合；app/isr/imu963ra/ips200pro/motor/encoder/em_track/pid/ctrl/app_params/key/screen/uart/vofa/nrf24/tof/tof_hold/proto；vl53l3cx/ 为 ST VL53L3CX ULD）
├── Drivers/                # HAL 库（勿改）
└── MDK-ARM/                # Keil 工程 four-wheel-drive_electromagnetic_car.uvprojx
remote-controller/          # 遥控器 CubeMX 工程（STM32F103C8T6，独立板）
├── remote-controller.ioc   # CubeMX 配置（引脚/时钟/外设）
├── .clangd / compile_flags.txt # VS Code clangd 配置（keil-clangd-setup 生成，勿删）
├── Core/Src|Inc/           # CubeMX 生成代码（保持生成状态）
├── code/                   # 用户模块（headline.h 聚合；oled_font/oled/key/joystick/proto/nrf24/app）
├── tools/gen_font.py       # OLED 点阵字库生成脚本（生成 code/oled_font.c，按需运行）
├── Drivers/                # HAL 库与 CMSIS（勿改）
└── MDK-ARM/                # Keil 工程 remote-controller.uvprojx
龙哥开源/                   # 课程参考实现（G431 + HAL），已 gitignore，不入库
```

## 三、构建与烧录

| 项       | 值                                                                                |
| -------- | --------------------------------------------------------------------------------- |
| 配置     | STM32CubeMX 6.17 打开 `.ioc`，改动后 GENERATE CODE                                 |
| IDE      | Keil MDK 5.33+，工程 `MDK-ARM/four-wheel-drive_electromagnetic_car.uvprojx`        |
| 编辑器   | VS Code + clangd：使用工程根 `.clangd`、`compile_flags.txt`（由 `.uvprojx` 生成，含 `code` 与 `code/vl53l3cx` 路径） |
| 输出     | `MDK-ARM/four-wheel-drive_electromagnetic_car/four-wheel-drive_electromagnetic_car.hex` |
| 烧录     | DAP-Link（SWD），Keil 下载算法用 STM32H7xx_DFP 自带                                 |
| 命令行构建 | `D:/keil5/UV4/UV4.exe -b "four-wheel-drive_electromagnetic_car/MDK-ARM/four-wheel-drive_electromagnetic_car.uvprojx" -j0 -o "D:/project/STM32/Level2Project-Electromagnetic_Line-following_4WD_Car/.tmp/keil_build.log"`（在项目根目录执行；`-r` 全量重建）。**编译验证一律走这条命令，必须带 `-j0`**（后台执行、不弹窗）；`-o` 日志须用绝对路径；退出码 `0` 无错无警、`1` 仅警告、`2` 有错，详情读日志 |
| 体积     | 2026-12-26 构建：Code=77284 B、RO=1280 B、RW=60 B、ZI=16320 B（ROM ≈76.8 KB / 128 KB = 60.0%，占 112 KB IROM 68.6%；RAM ≈16.0 KB / 1 MB；IROM1 限 112 KB，末尾 16 KB 为参数日志区；nrf24/tof/vl53l3cx 已接入并计入） |
| 新增文件 | 放 `code/`，`.c` 只 include `headline.h`；在 Keil 工程 `code` 组添加、IncludePath 末尾追加 `../code`（`vl53l3cx/` 另有 `../code/vl53l3cx`），否则不参与编译 |

**CubeMX 重新生成后必查 Keil 工程选项**：MicroLIB、调试器（DAP-Link）、下载算法、优化等级会被重置为默认，需重新设置并 Ctrl+S 保存工程。

**编译验证**：一律用上表命令行构建（`-j0` 后台无窗口）；不要不带 `-j0` 直接调用 UV4 或打开 μVision GUI 做编译验证，人工烧录、人工查看工程除外。

## 四、引脚分配（改代码前必读）

权威定义见 `docs/二级项目整体方案规划.md` 3.3 节（已按 DS12556 数据手册核对），此处为速查：

| 功能 | 引脚 |
| --- | --- |
| 编码器 FL（TIM5） | PA0/PA1 |
| 编码器 FR（TIM3） | PA6/PA7 |
| 编码器 BL（TIM4） | PD12/PD13 |
| 编码器 BR（TIM8） | PC6/PC7 |
| 电机 PWM ×4（TIM1，16 kHz） | PE9/PE11/PE13/PE14 |
| 电机方向 ×8 | PD3–PD10 |
| 电磁 ADC ×4（ADC1） | PA2/PA3/PA4/PA5（INP14/15/18/19）；H17（1×6）1–6 = PA2 / LC_3V3 / GND / PA3 / PA4 / PA5，接 OPM4A V3.3 模块 P2（OUT1 / VCC / GND / OUT2 / OUT3 / OUT4）；LC_3V3 = 3V3 经 R5 10 Ω + C14/C8 10 µF + L3 磁珠 + C15 100 nF |
| IMU（SPI2，IMU963RA，7.5 MHz） | PB12(CS)/PB13(SCK)/PB14(MISO)/PB15(MOSI) |
| 调试串口 USART1（唯一，走核心板烧录口） | PA9(TX)/PA10(RX) |
| STBY | PD11（两片 TB6612 并联） |
| 五向按键 | PE2–PE5（上/下/左/右，输入上拉） |
| IPS200PRO 屏（SPI1 只发送，30 MHz，引脚与原 SPI3 相同） | PB3(SCK)/PB5(MOSI)/PE10(CS)/PE12(RST)/PB4(INT，GPIO 输入上拉) |
| NRF24L01+ 遥控接收（SPI3，7.5 MHz） | PC10(SCK)/PC11(MISO)/PC12(MOSI)、PA15(CSN)、PB0(CE)、PC0(IRQ，可选) |
| 前置 ToF JH-dT2510-I2C（I2C2，400 kHz） | PB10(SCL)/PB11(SDA)、PC1(GPIO1/INT，可选)、PA8(XSHUT)；J8 6P 顺序 1=VIN(5V)/2=GND/3=SCL/4=SDA/5=GPIO1/6=XSHUT；模块 SCL/SDA 为 5V 域需主板 I2C 电平转换，XSHUT/GPIO1 为 3.3V 域且模块内 10k 上拉（主板不加下拉） |
| W25Q64 /CS（不使用，保持高） | PB6（输出 High；若排针引出加 10k 上拉） |
| 蜂鸣器 | 本版不配置（PE8 预留，未分配） |
| 5 ms 时基（200 Hz） | TIM6（内部；速度环 5 ms，转向环 10 ms） |

- 核心板：鹿小班 LXB750VB-P1，板载 8 针烧录口（5V/GND/DIO/CLK/3V3/RST/TXD/RXD），XTARK 无线 DAP 直插；主板不引烧录/串口
- TB6612 接法：每电机 1 路 PWM + 2 路 GPIO（AIN1/AIN2）；STBY 并联到 PD11 拉高
- 编码器 3.3V 供电，直连 MCU IO；内部上拉已启用（PA7 仅 3.3V 耐受，必须 3.3V 供电）
- PA13/PA14 走核心板 SWD 烧录口，不可占用；PA9/PA10 被烧录口串口占用，主板不可他用
- PB4 接 IPS200PRO 屏 INT（GPIO 输入上拉、轮询通讯就绪，不使能 EXTI；Serial Wire 调试下 PB4 可作 GPIO）；驱动 `ips200pro.c` 每包前等待 INT 高，超时返回 false（见 `docs/软件配置方案.md` 3.5 节）
- 方案 A 引脚约束（当前 CubeMX 与固件配置）：SPI3（PC10=SCK、PC11=MISO、PC12=MOSI）接 NRF24L01+，CSN=PA15、CE=PB0、IRQ=PC0，PC10–PC12 与核心板 TF 卡座共线不得插卡；I2C2（PB10=SCL、PB11=SDA）经主板 I2C 电平转换接 J8 5V 侧 SCL/SDA，PA8=XSHUT、PC1=GPIO1/INT 接前置 JH-dT2510-I2C ToF（VL53L3CX/VI5300 兼容；J8 6P 顺序 VIN(5V)/GND/SCL/SDA/GPIO1/XSHUT 与模块 1:1 直连；模块内 XSHUT/GPIO1 10k 上拉至 3.3V，主板 XSHUT 不加下拉；位置环建议 10–20 cm），固定车前侧朝前（当前仅用于定距跟随位置环与演示页/遥测显示，不参与循迹；拓展 3 避障、遥控避障检测等可选任务延后）；TF 卡座禁用、板载 W25Q64 不使用。新板待重新打板；旧板 v0.37 已开板（屏仍用 PB3/PB5 同一组引脚，SPI1 驱动可用；无 NRF24/ToF 接口）
- 所有模块物理位置与朝向装车后核对：FL/FR/BL/BR 为板级逻辑通道名；电磁按**方案 C 线圈布局**（安装见 `docs/图片/线圈安装图.svg` 与 `docs/电磁检测方案.md` 3.4 节）：外侧左右向一对 ±65 mm 做循迹（`EM_CH_TRACK_LEFT=CH0` PA2、`EM_CH_TRACK_RIGHT=CH3` PA5）、内侧前后向一对 ±22 mm 做元素（`EM_CH_ELEMENT_LEFT=CH1` PA3、`EM_CH_ELEMENT_RIGHT=CH2` PA4），4 个全部横躺（轴线水平）、下端离地 50–60 mm、排中心在底板前端前 90–120 mm；装车后核对通道接线与朝向，IMU 安装轴/符号、车轮正方向仍装车后按实车标定（方向表在 `motor.c`/`encoder.c`，左右归属与陀螺轴下标在 `ctrl.c`）

## 五、HAL 关键接口与工程约定

- **电机与编码器方案**：电机为轮趣 MG310P20（7.4V 额定、建议 7–13V、1:20 实际 1:20.409、GMR 500 线 AB 相、空载 500 rpm、额定 400 rpm、额定扭矩 0.4 kgf·cm、额定 ≤0.5A、堵转 ≤2.0A、不可堵转、70g、PH2.0 6P、3 mm 轴/25 mm 支架）4 台，3S 供电；轮径 65 mm（车模+电机 511 g + 65 mm 轮 142 g = 653 g；20° 坡额定可支撑总重约 1.33 kg，余量约 0.68 kg）。GMR 编码器 500 ppr：4×500×20.409 = 40818 计数/车轮转（标称 1:20 按 40000）；3S 空载 5 ms 增量约 2551–2895 计数（100% 占空比；85% 限幅约 2168–2461），16 位回绕周期约 113 ms，5 ms 读取安全；转换真实速度后 1 计数/5 ms ≈ 0.0010006 m/s（1 m/s ≈ 999.4 计数/5 ms）。GMR 模块供电/输出须 3.3V 兼容（PA7 仅 3.3V 耐受），PH2.0 6P 线序待核对
- 编码器：`HAL_TIM_Encoder_Start(&htim, TIM_CHANNEL_ALL)`；`__HAL_TIM_GET_COUNTER(&htim)` 读计数；`encoder_update()` 读取 5 ms 增量并换算真实速度，`encoder_get_delta()` 返回原始计数增量、`encoder_get_speed_mps()` 返回真实速度 m/s（计算不舍入，已按 `s_encoder_dir` 校正正负）
- PWM：16 kHz（TIM1 ARR=14999、PSC=0）；`HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_x)`；`__HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_x, ccr)`；启动 PWM 前调用 `__HAL_TIM_ENABLE_OCxPRELOAD(&htim1, TIM_CHANNEL_1..4)`（H7 HAL 无 CubeMX 开关）；`motor_set_pwm()` 接收带符号 CCR 整数比较值（int32_t），驱动内限幅 ±12750（85% 占空比）
- 速度量纲：所有速度统一用真实速度 **m/s（float，计算不舍入）**；`cruise_speed_mps`/`turn_speed_mps` 为 float，菜单 0.01 m/s 步进、屏幕与显示两位小数、调参不设上限（速度下限 0）；转向差速 Δv、速度 PID 误差/死区、转向输出限幅均为 m/s；`CtrlDebug` 速度/差速字段为 m/s（float 原值传输）。PID 浮点输出取整为 int32_t PWM 比较值 ±12750 送 `motor_set_pwm()`
- 装车标定位置：编码器计数方向在 `encoder.c` 的 `s_encoder_dir[4]`、电机驱动方向在 `motor.c` 的 `s_motor_dir[4]`（±1 手动改，驱动内部生效，控制层不处理）；控制层 `ctrl.c` 只保留 `s_wheel_side[4]` 左右归属（决定跟左/右目标）。
- 速度环与保护（`ctrl.c`，5 ms 拍）：四轮独立增量式 PID（目标/反馈均为 m/s，增益/限幅/死区取自 `g_app_params` 初始化时加载；输出限幅 ±12750 兼抗饱和）；循迹/遥控/定距跟随共用同一组左右目标状态（`CtrlSpeedAxis s_axis_left/right`，m/s float 不舍入）与 5 ms 统一入口 `ctrl_speed_update()`：左右目标由 `ctrl_step_base()` 按三档物理加速度步进（起步 `1.0 m/s²` = 0.005 m/s/拍、运行加速 `2.05 m/s²` = 0.01025 m/s/拍、减速 `5.14 m/s²` = 0.0257 m/s/拍；支持正负目标与过零换向：沿运动方向加速用起步/运行档，减速/过零换向用减速档，到位钳住不超调；单一 `s_launching` 在进入模式时置位，存在非零目标且两侧到达后清除），随后左右轮目标 = 斜坡后左右目标 −/+ 转向差速 Δv（m/s，不舍入；Δv 仅循迹非零且即时叠加不经过斜坡，外部模式为 0），四轮 PID 输出取整为 int32_t PWM 比较值 ±12750。循迹基础目标由元素决定（直道 `cruise_speed_mps`，其余元素 `turn_speed_mps`，失效保护 0）；遥控/定距跟随由 `ctrl_set_external_target(left_mps,right_mps)`（短临界区写同一组左右目标，硬限幅 ±1.80 m/s）传入，转向环不参与；`app_enter_mode()` 对非循迹模式在 `ctrl_init()` 后立即 `ctrl_set_external_target(0,0)` 清零目标，等待遥控安全门或定距位置环写入；不设软件堵转判断（本工程评估无堵转风险，输出限幅兼作保护）；每次进入运行模式前由 `app_enter_mode()` 调用 `ctrl_init()` 复位两环 PID、目标斜坡/失效/外部目标状态并按 `g_app_params` 最新值重设
- 转向环与元素（`ctrl.c`，10 ms `ctrl_steer_update()`，仅循迹 `APP_MODE_TRACK` 调用）：取 `em_track_get_features(&em)` 同一拍快照（`em.error`、`em.element_ratio`、`em.signal_valid`）与 `imu963ra_read()` 的陀螺 z 轴 `gyro[2]`（未就绪/读失败按 0），双PD 4 增益与 `steer_err_limit/out_limit/dead` 由 `ctrl_init()` 从 `g_app_params` 载入（进入模式时重载，运行期参数不变），输出差速 Δv（m/s，float 不舍入）；快照无效（采样链路不完整或 `signal_valid` 为假）时清 Δv 并复位双PD，连续 `g_app_params.em_invalid_stop_ticks` 拍（默认 10 拍 = 100 ms）后进入失效降速（基础目标 0），恢复有效后按当前元素速度步进回升；元素状态机（方案 C 线圈布局；阈值/拍数/角度取自 `g_app_params`，默认值在 `app_params.c`，待实车标定）：`TRACK_STRAIGHT`(0) / `TRACK_CURVE`(1) / `TRACK_SHARP_TURN`(2) / `TRACK_ROUNDABOUT`(3)；直道与普通弯道按 `|err|` 迟滞分级（`curve_err_enter` 0.15 / `curve_err_exit` 0.10，连续 `element_confirm_ticks` 5 拍 = 50 ms）；前后向对元素占比 `element_ratio` 达到 `element_enter_ratio`（默认 0.30）连续 5 拍进入元素候选 `TRACK_SHARP_TURN`（直角弯与圆环共用候选，降速至 `turn_speed_mps`），候选段每拍累计陀螺 z 轴转角（限幅 ±450°）并计拍数；`element_ratio` 回落到 `element_exit_ratio`（默认 0.15）以下连续 5 拍 = 元素结束，按当前 `|err|` 回直道/弯道；候选持续 ≥120 拍（1.2 s）或累计转角 ≥150° 升格 `TRACK_ROUNDABOUT`；圆环内累计转角 ≥330° 且 `|err| ≤0.10` 连续 5 拍出环回直道；左右向对 `err` 无零点折返/反号，环内不做方向锁定（双PD 直接用 `err`）；弯道/直角弯/圆环均用 `turn_speed_mps`；坡道识别与处理延后，自动停车延后；正差速使左轮减速、右轮加速，符号由增益正负与线圈标定确定；基础目标仅由元素状态机与失效保护写入
- 运行模式状态机（`app.c`/`app.h`/`isr.c`/`screen.c`/`proto.[ch]`）：`AppMode` = `APP_MODE_IDLE`(0 菜单/停车) / `APP_MODE_TRACK`(1 循迹) / `APP_MODE_REMOTE`(2 遥控) / `APP_MODE_HOLD`(3 定距跟随)，`volatile AppMode g_app_mode` 供 TIM6 分派控制环。入口：IDLE 阻塞在 `screen_menu()`（返回选择的运行模式），菜单「开始运行」(索引 0) 唯一进入 TRACK；「模式选择」子页（遥控模式/定距跟随/返回）进入演示模式；菜单循环每拍调 `app_menu_poll()` 轮询无线/ToF，收到遥控器 mode_req（1 遥控/2 定距跟随/3 退出，忽略 0 与非法）即退出菜单进入对应模式；运行中遥控器 mode_req 可切换演示模式或退出回 IDLE（TRACK 忽略全部遥控命令，无软退出，需复位/断电）。IDLE/切换瞬间 TIM6 每拍 `motor_stop_all()`；TRACK 关屏且忽略遥控命令；REMOTE 安全门：300 ms 内有效帧且 ARM=1、ESTOP=0 才输出目标（按 `speed_limit_mm_s` 与 ±1.8 m/s 限幅），否则目标 0（斜坡减速）；HOLD 收到 ESTOP=1 锁存零目标、ESTOP=0 解除，不依赖遥控帧；IDLE 遥测 `STOPPED=1`。`screen_menu()` 返回 `AppMode` 后由 `app_enter_mode()` 统一复位 `ctrl_init()` 与遥控状态并按模式调 `screen_mode_enter()`（TRACK 关背光；REMOTE/HOLD 切到「演示模式」运行页并背光 100）；退出运行经 `app_exit_to_menu()` 回 IDLE 后重新进入阻塞菜单；控制层无停车锁存/查询/解除接口
- ADC：初始化 `HAL_ADCEx_Calibration_Start(&hadc1, ADC_CALIB_OFFSET_LINEARITY, ADC_SINGLE_ENDED)`（16 位、4 Rank 扫描、64.5 cycles）后 `HAL_ADC_Start` 使能并保持 ADC 使能；TIM6 每 2 拍（10 ms，100 Hz，与转向环同拍）中断内 `em_track_update()` 连续 5 轮 `HAL_ADC_Start` 重启规则组转换 → 逐 Rank 有界自旋等 `ADC_FLAG_EOC` → `HAL_ADC_GetValue`，4 Rank 读完自旋等 `ADC_FLAG_EOS` 确认序列结束 → 逐通道去极值平均（去 1 最大/1 最小，剩余 3 次均值）；不调用 `HAL_ADC_PollForConversion`/`HAL_ADC_Stop`（`HAL_GetTick` 超时在优先级 0 的 TIM6 中断里不推进）；方案 C 线圈布局解算：循迹对 `track_sum = raw[CH0]+raw[CH3]`（左右向一对，感 `B_x`），`err=(raw[CH0]−raw[CH3])/track_sum`（单调不反号，∈[-1,1]；`track_sum < g_app_params.em_sum_min` 或为 0 时置 0）；元素对 `element_sum = raw[CH1]+raw[CH2]`（前后向一对，感 `B_y`），`element_ratio = element_sum/sum`（直道 ≈0，横过车道的导线靠近时增大，用于元素候选触发）；同时算特征：`norm[i]=raw[i]/sum`（四者和为 1，CH1+CH2 即 `element_ratio`）、`sum=track_sum+element_sum`、`track_sum`、`element_sum`，`em_track_get_features()` 临界区拷贝（`EmTrackFeatures`），通道映射宏 `EM_CH_TRACK_LEFT=CH0`、`EM_CH_TRACK_RIGHT=CH3`、`EM_CH_ELEMENT_LEFT=CH1`、`EM_CH_ELEMENT_RIGHT=CH2`（默认按方案 C 安装图，装车后核对）；停在菜单/停车态（`APP_MODE_IDLE`）时 TIM6 保持 `encoder_update()`/`em_track_update()` 采样、跳过控制环并输出 PWM 0；任一轮失败清横偏与特征并置无效；`em_track_get_raw()` 返回滤波后预归一化值；有效性 `em_track_is_valid()` = 采样链路完整 && 幅值判据有效（`sum < g_app_params.em_sum_min`（默认 2000）或任一通道 `≥ g_app_params.em_adc_sat_threshold`（默认 65000）判无效，默认值在 `app_params.c`、待实车标定；幅值无效时横偏返回 0，控制层按失效降级）；不用 DMA
- 串口：USART1（115200 8N1）用中断 + 环形缓冲非阻塞只发送（`code/uart.c`，`HAL_UART_Transmit_IT`，TX 512 B，未用 DMA），串口只用于调试输出（VOFA 波形），不接收命令；`vofa_send` 在发送空间不足时整帧丢弃；发送方向只允许 JustFloat 帧，不得混入文本回显/日志；调参走非运行态屏幕菜单
- 参数保存：`app_params.c` 用内部 Flash 末尾 16 KB 追加日志（运行期只编程不擦除，512 槽 × 32 B，每个槽 1 个 Flash word，version=4，magic/version/seq/CRC32 + 两速度（m/s float）/转向 KP/KP2/KD/KD2 共 6 个 float；两速度直接以 float 保存/恢复，转向 4 增益经 `s_saved_fields[4]` 指针引用；version≠4 的旧记录加载时跳过；速度环全部参数、转向 `err_limit/out_limit/dead`、定距跟随 `hold_*`、元素识别阈值、电磁幅值有效性阈值与失效拍数不进菜单/Flash，只改 `app_params.c` 顶部 `APP_DEFAULT_*` 默认值）；Flash word 编程函数在 `.ramfunc`（AXI SRAM）执行，H7 单 bank 不能在 Flash 取指时编程；仅掉电保持——重新下载固件会擦除整个 128 KB Sector 0（含参数日志），参数会丢失
- 参数表：`AppParams`（`app_params.h`）全部字段的默认值见 `app_params.c` 顶部 `APP_DEFAULT_*`；逐项字段/默认值/单位/菜单与 Flash 归属说明见 `docs/二级项目整体方案规划.md` 5.5（菜单可调两速度与转向 4 增益并存 Flash，其余只改默认值重编译）
- 屏幕与菜单：屏幕为发车必需外设，`app_init` 依次调用 `ips200pro_init()`、`screen_init()` 显示启动页（「IPS200PRO 自检」+ 绿色「驱动自检 OK」+ 中文显示行；初始化返回值当前未检查；菜单内任一屏幕发送/创建失败直接 `Error_Handler()`）。`screen_menu()` 返回 `AppMode`：主菜单 6 项「开始运行（循迹）/ 模式选择 / 速度参数 / 转向环参数 / 传感器数据 / 系统·保存」，模式选择子页 3 项「遥控模式 / 定距跟随 / 返回」；其余页内容不变（系统页保存/恢复默认，速度页 0.01 m/s 步进、两位小数、不设上限，转向增益不设限，传感器数据页只读 m/s 速度/原始计数/电磁四通道/横偏与有效标志、左键返回、100 ms 刷新）；页面/标签只创建一次并复用；进入菜单先快照按键位图，已按住的键须松开重按才触发；菜单进入时点亮背光（100），循环每拍调 `app_menu_poll()` 处理遥控器模式请求；`screen_mode_enter(AppMode)`：循迹关背光（失败 `Error_Handler()`），遥控/定距跟随切到首次懒创建的「演示模式」运行页并点亮背光。`screen_run_show()` 供演示模式 10 Hz 刷新 5 行运行页（遥控：状态/目标/实际/ToF；定距跟随：状态/目标距离/实测距离/实际速度与目标数）；菜单内任一屏幕发送/创建失败直接 `Error_Handler()`（此时 PWM 已为 0）；键值映射按 `key.c` 的 0 上、1 下、2 左、3 右；按键只在菜单/IDLE 使用，循迹运行期关屏且不使用按键与遥控器命令；屏 INT 接 PB4 输入上拉，`ips200pro.c` 每包前等待 INT 高（超时返回失败），SPI1 半双工只发送（屏无 MISO）
- 发车延时与软启动：`screen_menu()` 选开始运行（循迹）返回后，`app_enter_mode(APP_MODE_TRACK)` 先 `screen_mode_enter()` 关背光再 `HAL_Delay(1000)`（期间 `APP_MODE_IDLE`，TIM6 每拍 `motor_stop_all()`、采样继续），随后 `ctrl_init()` 放行控制；`ctrl_init()`（经 `ctrl_reset_runtime()`）置 `s_launching=true`，左右目标 m/s 从 0 按物理加速度步进上升：起步 1.0 m/s²（0.005 m/s/拍，到 1 m/s 约 1 s）、运行加速 2.05 m/s²（0.01025 m/s/拍）、减速 5.14 m/s²（0.0257 m/s/拍），基础速度达到当前目标后清除 `s_launching`；速度环 PID 状态在 `ctrl_init()` 清零，不会阶跃给 PWM；三模式共用同一 `ctrl_step_base()` 三档步进（支持正负目标与过零换向）
- 主循环：`app_main` 用 `HAL_GetTick` 时间片调度（不加阻塞延时）：IDLE 态阻塞在 `screen_menu()`；运行态 10 ms 节拍做按键状态机 `key_read()`（运行期不消费）、`app_radio_retry()`/`app_radio_poll()`（NRF24 收帧解析、按模式处理、组遥测并装载 ACK payload）、`app_tof_poll()` 读 ToF 缓存（仅非循迹模式调用，HOLD 模式每 1 s 重试 `tof_init()`；循迹期间不轮询 ToF，进入循迹清缓存）；100 Hz 节拍发送 8 通道 VOFA JustFloat 调试波形（电磁元素标定通道（方案 C）：CH0–CH3 `em.norm[0..3]` 四路归一化（CH0 左·左右向 / CH1 左·前后向 / CH2 右·前后向 / CH3 右·左右向；CH1+CH2 即 `element_ratio`）、CH4 `track_error`、CH5 `gyro_z_dps`、CH6 `track_element`、CH7 `element_angle_deg`；`CtrlDebug` 含 `element_angle_deg` 元素段累计转角）；REMOTE/HOLD 另按 100 ms 刷新演示运行页；运行态 VOFA 照常发送（菜单期间主循环阻塞、不发送）；实时控制全在 TIM6 回调（5 ms `encoder_update`；每 2 拍 `em_track_update` + TRACK `ctrl_steer_update` / HOLD `app_hold_control_tick`；每 5 ms 拍运行态统一调用 `ctrl_speed_update()`，IDLE 调用 `motor_stop_all()`）
- 无线协议与遥控/定距跟随：`proto.[ch]` 32 字节帧（magic 0x52/version 0x02/type 0x01 控制 0x02 遥测，CRC-16/CCITT-FALSE 覆盖字节 0–29，小端）；上行 flags bit0 ARM/bit1 ESTOP、字节 6–7 速度上限 mm/s、8–9/10–11 左右目标 mm/s、偏移 14 `mode_req`；下行 status bit0 TOF_VALID/bit1 STOPPED/bit2 REMOTE_ACTIVE/bit3 TOF_READY、6–9/10–13/14–17 左右/平均速度 float m/s（IEEE-754 小端）、18–19 ToF 距离（无效 0xFFFF）、20 目标数、偏移 21 `mode`（PROTO_MODE_IDLE/TRACK/REMOTE/HOLD 与 AppMode 数值一致）；遥测左右/平均速度直接取 `ctrl_get_debug()` 的 m/s float（不做 int16 换算）。遥控模式目标 mm/s÷1000 后按 `speed_limit_mm_s` 与硬限幅 ±1.8 m/s 限幅送入 `ctrl_set_external_target()`（主循环每 10 ms 复查帧超时）。定距跟随关闭条件下 `app_hold_control_tick()`（TIM6 10 ms）用 ToF 缓存（主循环临界区写：`valid`/距离/目标数，>200 ms 无新数据判无效）与四轮编码器平均速度调用 `tof_hold_update()`（`app_params.hold_*`：目标 150 mm、死区 ±10 mm、kp 1.0、kd 0.2、限幅 0.30 m/s；死区内 0，远→前进/近→后退，阻尼只减弱不反向），结果写入左右同速外部目标；ESTOP=1 合法帧锁存零目标，ESTOP=0 解除；ToF 未就绪/无目标零目标
- IMU963RA 零偏：陀螺三轴零偏为 `imu963ra.c` 顶部的编译期常量 `IMU963RA_GYRO_BIAS_X/Y/Z_DPS`（已按静止采集均值填入：X=0.169706、Y=-0.310408、Z=-0.229547 dps），`imu963ra_read()` 输出角速度时扣除；初始化不做自动静止采样。初始化失败不阻塞启动，控制环按陀螺 0 处理；电磁检测不需要零偏常量（差和比以左右平衡为零点，ADC 内部偏移/线性度已在 `em_track_init` 校准）
- NRF24L01+ 遥控接收驱动（`code/nrf24.[ch]`，SPI3 7.5 MHz、软件片选）：`nrf24_init()` 回读 RF_CH 确认模块在线并配置 Pipe0 接收（5 字节地址 `{0x43,0x41,0x52,0x30,0x31}` "CAR01"、32 B 静态负载、1 Mbps/0 dBm、2 字节 CRC、自动应答 + `FEATURE.EN_ACK_PAY=1`、PRX），失败返回 false 不阻塞启动；`nrf24_data_ready()`（读 STATUS.RX_DR）/`nrf24_read_payload()`/`nrf24_flush_rx()`/`nrf24_is_ready()`/`nrf24_load_ack_payload()`（`FLUSH_TX` 后 `W_ACK_PAYLOAD 0xA8` 写 32 B 到 Pipe0 TX FIFO，下一帧上行数据的自动应答带回遥测，延迟一帧约 20 ms）；IRQ=PC0 未使用（轮询 RX_DR）；底层 `HAL_SPI_TransmitReceive` 阻塞超时 10 ms、依赖 SysTick，只在主循环/菜单循环调用，不得在 TIM6 中断内调用；无线参数与 `docs/遥控器方案.md` 一致；已由 `app.c` 接入（`app_init` 一次 + 失败每 1 s 重试，`app_radio_poll()` 每 10 ms 轮询，每次合法帧后 `app_telemetry_load()` 组帧装载）
- 前置 ToF 驱动（`code/tof.[ch]` + `code/vl53l3cx/` ST VL53L3CX ULD，I2C2 400 kHz）：`tof_init()` 经 PA8/XSHUT 复位（拉低 2 ms→拉高 2 ms）→ 读 ID（0xEAAA）→ ULD 初始化 → `VL53L3CX_PROFILE_MEDIUM` + 30 ms 周期 → 异步连续测距，失败返回 false 不阻塞启动；`tof_read(TofResult*)` 非阻塞读取一帧新数据，输出最近有效目标距离（mm，RangeStatus=0）、目标数（≤4）与 valid；`tof_is_ready()`；内部使用 `HAL_Delay`/`HAL_GetTick` 与 HAL I2C 阻塞收发（超时 100 ms），只在主循环调用，不得在 TIM6 中断内调用；已由 `app.c` 接入（`app_init` 一次，定距跟随模式每 1 s 重试；菜单与遥控/定距跟随主循环 `app_tof_poll()` 读取并临界区更新缓存，>200 ms 无新数据判无效，循迹期间不轮询并清缓存；TIM6 中断只用缓存值）；定距跟随位置环计算在 `tof_hold.[ch]`（纯函数 `tof_hold_update(valid, distance_mm, speed_mps)`，参数取 `g_app_params.hold_*`）
- 时基：HAL 用 SysTick；控制周期用 TIM6 中断
- 中断回调统一在用户模块实现（`HAL_TIM_PeriodElapsedCallback` 等），`stm32h7xx_it.c` 保持生成状态

## 六、编码与工程陷阱（H7 专属）

1. **DMA 不能访问 DTCM**（0x20000000 区域）：ADC/串口 DMA 缓冲必须放 AXI SRAM（0x24000000）或 D2 域 SRAM，不能用栈上数组。
2. **D-Cache 一致性**：D-Cache 已启用，DMA 读写缓冲需做 cache 维护（`SCB_CleanInvalidateDCache_by_Addr`）或用 MPU 配 non-cacheable 区域。
3. **ADC 时钟与采样档位**：16 位模式内核时钟 ≤50 MHz（当前 PLL2P 40 MHz）；H7 采样档位只有 1.5/2.5/8.5/16.5/32.5/64.5/387.5/810.5，**无 47.5 档位**，当前四路均 64.5 cycles。
4. **SPI123 内核时钟 ≤200 MHz（VOS0）**：不能把 PLL1Q（480 MHz）作 SPI123 时钟源（CubeMX 时钟树红色）；当前 PLL3P 60 MHz（PLL3 M=5/N=48/P=4）：SPI1 /2=30 MHz（屏）、SPI2 /8=7.5 MHz（IMU）、SPI3 /8=7.5 MHz（NRF24）。
5. **CubeMX 时钟自动求解会改坏时钟**：弹窗 "automatic clock issues solver" / "Resolve Clock Issues" 会重算全部 PLL 的 M/N/P 参数，可能破坏当前 480 MHz 配置；出现红色一律手动修正并选 No。
6. **TIM1/TIM8 的 PWM 输出受 MOE 门控**：HAL 的 `HAL_TIM_PWM_Start` 会自动置位；若改互补/刹车配置需显式核对。
7. **TIM1 CCR 预装载**：H7 HAL 的 `TIM_OC_InitTypeDef` 无 OCPreload 字段、CubeMX 无该选项，代码用 `__HAL_TIM_ENABLE_OCxPRELOAD`。
8. **CubeMX 重新生成会重置 Keil 工程选项**（MicroLIB、调试器、优化等级），每次生成后检查；自定义 scatter `four-wheel-drive_electromagnetic_car.sct`（IROM 0x1C000、`.ramfunc` 放 AXI SRAM）也需核对未被改回。
9. **128 KB Flash 预算**：当前工程 Code=77284 B / RO=1280 B（≈76.8 KB，占 112 KB IROM 68.6%、占 128 KB 60.0%；nrf24/tof/vl53l3cx 已接入并计入）；IROM1/自定义 scatter 限 `0x08000000` 起 `0x1C000`（112 KB），末尾 16 KB（`0x0801C000–0x0801FFFF`）留作参数追加日志（512 槽 × 32 B，运行期不链接不擦除；重新下载固件会擦除整扇区）；`.ramfunc` 放 AXI SRAM；-Os、MicroLIB、避免浮点 printf；大块数据放外部 QSPI。
10. **C 规范**：C99、`stdint.h` 固定宽度类型、禁止 `malloc`、命名小写下划线、项目代码（含工具脚本；CubeMX/HAL 生成代码除外）不使用三目运算符（C 用 if/else，Python 用 if/else 语句替代）（详细规则见 `~/.claude/rules/c-embedded.md`，读写 .c/.h 时自动注入）。
11. **git**：本地仓库，无远程；提交信息 `<类型>: <中文描述>`，不写 AI 署名。
12. **TIM6 中断内不能依赖 HAL 的 SysTick 超时**：TIM6 抢占优先级 0 高于 SysTick 15，`HAL_GetTick()` 在 TIM6 中断内不会推进；不得在 TIM6 中断调用依赖 `HAL_GetTick` 超时的 HAL 阻塞接口。ADC 已改有界自旋等 EOC/EOS；`imu963ra.c` 的 SPI2 读写也已改为固定自旋上限的有界轮询（`IMU963RA_SPI_SPIN_LIMIT`，正常 13 字节 @7.5 MHz 约 15 µs，异常到上限返回 false），不再调用 HAL SPI 阻塞接口，可在 TIM6 控制中断中调用；`nrf24.c`、`tof.c` 使用 HAL 阻塞接口，仅主循环调用。

## 七、待确认项

1. 实车标定与整定：电机 MG310P20 GMR 500 线 + 65 mm 轮 + 3S 已写入固件（速度域 m/s，Flash version=4）；速度环/转向增益当前默认 0，按实车在 m/s 域整定巡航/弯道速度与 PID/双PD 增益（速度环参数、转向 `err_limit/out_limit/dead`、定距跟随 `hold_*`、元素识别阈值、电磁幅值阈值与失效拍数不进菜单/Flash，只改 `app_params.c` 顶部 `APP_DEFAULT_*` 默认值；菜单可调两速度与转向 4 增益并存 Flash）
2. 编码器/接口核对：GMR 500 线模块供电/输出须 3.3V 兼容（PA7 仅 3.3V 耐受），PH2.0 6P 线序实测核对；手动转一圈核对每车轮 40818 计数与方向；MG310 用 25 mm 支架与 3 mm D 型轮毂（原 MG513 为 37 mm 级支架/粗轴）；65 mm 轮已定（比 85 mm 底盘低约 10 mm），复核离地间隙与线圈高度
3. 电池：3S 锂电已定（11.1V 标称/12.6V 满电，≥2000 mAh、持续 ≥3A、C≥25C；MG310 建议 7–13V，满电接近上限需监控温升）
4. 电磁线圈来源（自绕 / 成品电感）
5. 屏 INT 接 PB4 的握手验证：CubeMX 配 PB4=GPIO_Input + Pull-up、不使能 EXTI（SYS Debug=Serial Wire）；驱动每包前等 INT 高（300 ms 超时）；核心板桌面已验证显示/参数菜单正常，新板按 PB4 走线；旧板 v0.37 若未走线需飞线或改版并整机复核
6. 装车后标定项：线圈按方案 C 安装（`docs/图片/线圈安装图.svg`：外侧左右向一对 ±65 mm / 内侧前后向一对 ±22 mm、4 个全部横躺、下端离地 50–60 mm、排中心在底板前端前 90–120 mm），核对通道接线（CH0 左·左右向 / CH1 左·前后向 / CH2 右·前后向 / CH3 右·左右向）与朝向；电机与编码器↔车轮位置及正方向、IMU 安装轴与角速度符号；`element_enter_ratio`/`element_exit_ratio`、`curve_err_*` 等元素阈值按实测 err 与 `element_ratio`（VOFA CH1+CH2 归一化占比）标定
7. 新板（方案 A）打板与 NRF24/ToF 实测：新板重新打板后按 `docs/软件配置方案.md` 第 6 节实测 NRF24 收发（含 ACK payload 遥测）与 ToF 距离（含 10/20/30 cm 标定）；车端三模式/遥控器多层菜单/位置环演示已实现并完成主机协议与位置环测试，整机联调（遥控器 ↔ 车端 NRF24/ToF、演示运行页、遥控器切模式/急停、定距跟随整定）待硬件完成（详见 `docs/遥控器方案.md`）

已确认范围：菜单/IDLE 态使用屏幕与按键；循迹运行期关屏且不接受遥控器命令（无软退出，需复位/断电）；串口只用于调试发送（VOFA 波形），不接收命令；遥控/定距跟随运行期屏幕保持点亮显示运行页（不消费按键）；速度环参数、转向限幅/死区、定距跟随 `hold_*`、元素识别阈值与电磁幅值有效性阈值不使用菜单调参（只改 `app_params.c` 顶部 `APP_DEFAULT_*` 默认值）；圆环/直角弯识别与直道/弯道分级已实现（阈值默认在 `app_params.c`，待实车标定）；坡道识别与处理、自动停车、接近开关驱动延后。

## 八、遥控器工程（remote-controller/）

配套遥控器（与车端 NRF24 接收配套，原理图 `docs/原理图和尺寸图/遥控器原理图.pdf`）：STM32F103C8T6（64 KB Flash / 20 KB RAM）+ NRF24L01P-R 裸片 + AT2401C PA/LNA + 0.96 寸 SSD1306 I2C OLED + 双摇杆 + 12 键。完整方案见 `docs/遥控器方案.md`，此处为速查。

| 功能 | 引脚与配置 |
| --- | --- |
| 摇杆 ADC（LH/LV/RH/RV） | PA0–PA3 = ADC1_IN0–IN3；12 位，Scan + Continuous + 软件触发，4 Rank CH0–CH3，55.5 cycles；DMA1_Channel1 P2M 半字 Memory 递增 Circular；ADC 时钟 12 MHz（/6） |
| 按键 K1–K12（低有效接 GND） | K1=PA6、K2=PA7、K3=PB0、K4=PB1、K5=PB2、K6=PB10、K7=PA11、K8=PA12、K9=PB5、K10=PB6、K11=PA4（左摇杆按下）、K12=PA5（右摇杆按下）；全部 GPIO_Input + 内部 Pull-up（板载无外部上拉） |
| nRF24 CE / CSN / IRQ | CE=PB11（GPIO 输出推挽，初始 Low）、CSN=PB12（GPIO 输出推挽，初始 High）、IRQ=PA8（GPIO 输入上拉，不使能 EXTI） |
| nRF24 SPI | SPI2：PB13=SCK、PB14=MISO、PB15=MOSI；Full-Duplex Master，8 bit，Mode 0（CPOL Low / CPHA 1Edge），NSS 软件（PB12 GPIO），Prescaler /4 = 9 MHz（APB1 36 MHz，≤10 MHz），MSB；无 DMA/中断 |
| OLED（SSD1306） | I2C1 重映射 PB8=SCL / PB9=SDA（`__HAL_AFIO_REMAP_I2C1_ENABLE()`，AF 开漏，板载 4.7 kΩ 上拉）；Fast Mode 400 kHz；7 位地址 0x3C（HAL 地址字节 0x78）；RES# 为硬件 RC 复位，无 MCU 控制脚 |
| 时钟 / 系统 | HSE 8 MHz ×9 = 72 MHz；AHB 72、APB1 36、APB2 72；Flash latency 2；LSE/USB 不启用；SYS Serial Wire（PA13/PA14）+ SysTick 1 ms；NVIC Priority Group 4，不使能任何外设中断（含 DMA1_Channel1） |
| 未接/未用 | PA9/PA10（无 UART，调试走 SWD/OLED）、PA15、PB3、PB4、PB7、PC13–PC15 未配置；无蜂鸣器；LED1/LED2 为 TP4057 充电指示 |

- **PA/LNA 控制**：AT2401C 的 RXEN 由 CE 经 R13 1 kΩ / R12 10 kΩ 分压驱动，TXEN 经 R10 1 kΩ 接 nRF24 VDD_PA/L2 节点，MCU 只控 CE（PB11）。
- **首版功能与协议**（详见 `docs/遥控器方案.md`）：左摇杆 Y 直线油门（前进/后退）、左摇杆 X 转向（极坐标混控：圆形限幅，斜推 = 斜前方行进，外轮保持油门、内轮乘 (1−|xt|) 减速不反转，横向剩余转原地转）、右摇杆 X 原地自转叠加；各轴按实测端点归一化 ±1、死区仅中心 ±0.05（`JOYSTICK_SIGN_*`、`JOYSTICK_*_RAW_MIN/MAX` 待装板标定），目标 = 比例 × 速度上限（默认 0.50 m/s，按键 50 mm/s 步进，范围 0–1800 mm/s）；K5/K6 速度上限 ±，K12（右摇杆按下）急停锁存/解除（全页面有效）；K11（左摇杆按下）开关多层菜单，菜单内 K1 上 / K2 下 / K3 确认 / K4 返回：主菜单「模式选择 / 速度上限 / 返回驾驶」，模式选择子页「遥控模式 / 定距跟随 / 返回」（遥控器只能选择这两个演示模式，不能请求循迹），速度上限子页 K3 进入编辑后 K1/K2 ±50 mm/s；确认模式后回驾驶界面持续发送 `mode_req`（1 遥控 / 2 定距跟随）直至遥测 `mode` 匹配或 1.5 s 超时显示「切换失败」；菜单打开时驾驶目标强制 0 且退出后须摇杆回中重新使能；OLED 驾驶界面 5 行：行 0「车端模式 状态」（如 `遥控 正常` / `定距跟随 摇杆回中` / `-- 失联` / `切换中` / `切换失败`，优先级 急停 > 失联 > 提示 > 正常；状态 摇杆回中 > 正常）、行 1 上限、行 2 目标（仅车端处于遥控模式显示本地合成目标，其余 `--`）、行 3 实际速度、行 4 ToF；上行控制帧 50 Hz、下行遥测走 nRF24 ACK payload；协议 32 字节静态负载，magic 0x52/version 0x02/type 0x01 控制、0x02 遥测，CRC-16/CCITT-FALSE，小端，上行速度字段单位 mm/s、下行遥测速度字段 float m/s；上行偏移 14 `mode_req`（0 无/1 遥控/2 定距跟随/3 退出回菜单），下行偏移 21 `mode`（0 菜单/1 循迹/2 遥控/3 定距跟随）。
- **无线参数匹配车端 `four-wheel-drive_electromagnetic_car/code/nrf24.h`**：`RF_CH=76`（2476 MHz）、1 Mbps / 0 dBm（`RF_SETUP=0x06`）、5 字节地址 `{0x43,0x41,0x52,0x30,0x31}`（"CAR01"，发射端 `TX_ADDR` 与 `RX_ADDR_P0` 都写）、32 字节静态负载（`RX_PW_P0=32`、`DYNPD=0`）、Pipe0 自动应答（`EN_AA=0x01`）、2 字节 CRC；上下行 32 字节帧格式见 `docs/遥控器方案.md` 第 9 节。
- **构建**：`D:/keil5/UV4/UV4.exe -b "D:/project/STM32/Level2Project-Electromagnetic_Line-following_4WD_Car/remote-controller/MDK-ARM/remote-controller.uvprojx" -j0 -o "D:/project/STM32/Level2Project-Electromagnetic_Line-following_4WD_Car/.tmp/keil_build_remote.log"`（在项目根目录执行，`-r` 全量重建）；2026-12-26 全量构建 0 Error / 0 Warning（Code=32548 B、RO=4652 B、RW=12 B、ZI=3076 B，ROM ≈36.3 KB / 64 KB，RAM ≈3.0 KB / 20 KB）；Keil 为 AC6 V6.24、CMSIS_AGDI（DAP-Link）、`STM32F10x_128.FLM`，输出 `remote-controller/MDK-ARM/remote-controller/remote-controller.hex`；`.clangd` / `compile_flags.txt` 由 `keil-clangd-setup` 生成（Cortex-M3、无 FPU、含 `code` 路径）；CubeMX 重新生成后核对 Keil 选项、`code` 组与 `../code` IncludePath；SWD 烧录/调试用 CMSIS-DAP Max Clock **1 MHz**（实测 10 MHz 读回非法 IDCODE `0x13200467` 显示 Unknown device，1 MHz 正常识别 `0x1BA01477`）。
- **固件**：`code/` 8 个模块（`headline`/`oled_font`/`oled`/`key`/`joystick`/`proto`/`nrf24`/`app`）已挂入 Keil `code` 组，`main.c` USER CODE 区调用 `app_init()`/`app_main()`；主循环无中断、`HAL_GetTick` 时间片：10 ms（按键/摇杆/菜单状态机/目标/外设重试/OLED 发 1 页）、20 ms（组帧含 mode_req + NRF24 PTX 发送 + ACK 遥测解析，50 Hz）、100 ms（重建驾驶界面或多层菜单，10 Hz，8 页约 80 ms 刷完）。OLED 为 SSD1306 1024 B 页格式帧缓冲，5 行（y=0/13/26/39/52），ASCII 7×12 + 37 个汉字 12×12（`tools/gen_font.py` 生成 `oled_font.c`）；失联判据：500 ms 无硬件 ACK（TX_DS），遥测单独 500 ms 新鲜度；发送目标在 ARM=0、ESTOP=1、失联、菜单打开或模式切换请求中强制 0（OLED 目标行显示本地摇杆合成值，失联不影响刷新与上限调节）；上电/急停解除/退出菜单/模式切换后需摇杆回中重新使能（`JOYSTICK_SIGN_*` 与每轴端点 `JOYSTICK_*_RAW_MIN/MAX` 待装板标定；死区仅中心 ±0.05，外围无死区）；OLED/NRF24 初始化失败不阻塞、每 1 s 重试；协议编解码与 CRC-16/CCITT-FALSE、定距跟随位置环已用主机测试（对照 `docs/遥控器方案.md` 9.4 示例帧，含 mode 字段）。
- **状态**：遥控器端固件已完成多层菜单与模式请求（细节见 `docs/遥控器方案.md` 12.3/12.4），车端三模式状态机、ACK payload 遥测与定距跟随已实现，两端 Keil 全量构建均 0 Error / 0 Warning；遥控器板已实机烧录验证 OLED 显示、摇杆与按键交互（SWD 1 MHz）；PB11/PB12 输出速度当前 Low（SPI 边沿不足可改 High）；待做：摇杆符号与每轴端点标定（`JOYSTICK_SIGN_*`、`JOYSTICK_*_RAW_MIN/MAX`）、按键丝印核对、OLED 方向核对、NRF24 PTX/PRX 与 ACK payload 实测、TOF 距离标定、定距跟随参数（`hold_*`）与速度环/转向增益整定、遥控器与车端整机联调。

## 参考

- 总体方案：`docs/二级项目整体方案规划.md`
- 数据手册：STM32H750xB DS12556 Rev 8（引脚复用、ADC 通道、电气特性）
- HAL 固件：STM32CubeH7 V1.13.1（`Drivers/STM32H7xx_HAL_Driver`）
- 课程参考实现：`龙哥开源/测控二级项目/报告/测控二级项目.pdf`（G431 + EG2132 + HAL）
- 逐飞驱动移植参考（只读，GBK 编码，勿直接复制文件）：`D:\project\NXP\RT1064_Library-master\SeekFree_RT1064_Opensource_Library\libraries\zf_device\` 的 `zf_device_imu963ra.[ch]` 与 `zf_device_ips200pro.[ch]`
