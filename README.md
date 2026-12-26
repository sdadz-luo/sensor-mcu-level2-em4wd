# 电磁循迹四驱小车

本项目是测控二级项目（传感器与单片机应用综合实践）的电磁循迹四驱小车固件工程：STM32H750VBT6 核心板 + TB6612 四路驱动 + 4 路电磁线圈循迹，目标是在 PVC 赛道（含圆环、坡道、直角弯）上全自主行驶。同仓库另有配套遥控器固件工程 `remote-controller/`（STM32F103C8T6 + NRF24L01P-R/AT2401C + 0.96 寸 I2C OLED + 双摇杆与 12 键），用于摇杆手动驾驶。

## 当前状态

- **车端固件**：CubeMX 外设配置按方案 A 完成（屏 SPI1、NRF24L01+ 遥控接收 SPI3、前置 VL53L3CX ToF I2C2）；`code/` 18 个用户模块与 `code/vl53l3cx/`（ST VL53L3CX ULD）已挂入 Keil 工程，`app_init` / `app_main` 已接入 `main.c`；2026-12-26 构建 0 Error / 0 Warning（Code=77284 B、RO=1280 B、RW=60 B、ZI=16320 B ≈ 76.8 KB ROM，占 112 KB IROM 68.6% / 128 KB 60.0%）。
- **已实现**：按键扫描；IPS200PRO 协议屏驱动与启动页；参数菜单（屏幕为必需外设，上电必停菜单；主菜单含模式选择子页「遥控模式 / 定距跟随」；速度 m/s 0.01 步进、两位小数、不设上限；转向 KP/KP2/KD/KD2 不设限；传感器数据只读页；选开始运行先关屏延时约 1 s 后进入循迹；循迹运行期忽略遥控器命令且无软退出，需复位/断电）与内部 Flash 追加日志保存；运行模式状态机（IDLE/TRACK/REMOTE/HOLD）；USART1 中断环形缓冲只发送与 VOFA+ JustFloat 调试波形（8 通道 @100 Hz，运行态发送；当前为电磁元素标定通道：四路归一化、横偏、陀螺 z、元素、元素累计转角）；IMU963RA 六轴驱动（陀螺零偏为 `imu963ra.c` 手填常量）；四路编码器计数与真实速度换算（MG310P20 GMR 500 线，40818 计数/车轮转，65 mm 轮，输出 m/s）；电磁四通道采样、方案 C 线圈解算（`em_track`：左右向一对 CH0/CH3 循迹差比和 `err`、前后向一对 CH1/CH2 元素对占比 `element_ratio`、归一化特征，幅值有效性阈值默认在 `app_params.c`；安装见 `docs/图片/线圈安装图.svg`）；TB6612 四路电机驱动（方向表在 `motor.c`）；`ctrl` 控制层（四轮速度增量式 PID、双PD 转向、直道/弯道/直角弯/圆环元素状态机（直道/弯道按 |err| 迟滞，元素对占比触发直角弯/圆环候选，陀螺累计转角区分；阈值等默认值在 `app_params.c`，待实车标定）、电磁失效降速、三模式共用统一目标斜坡与速度环（`ctrl_speed_update()`，`ctrl_step_base()` 支持正负目标）、三档物理加速度步进 1.0/2.05/5.14 m/s²、`ctrl_set_external_target` 供遥控/定距跟随写入左右目标）；NRF24 PRX + ACK payload 遥测（`proto.[ch]`）；ToF 接入与定距跟随位置环 `tof_hold`（目标 150 mm、死区 ±10 mm、限幅 ±0.30 m/s）。
- **模式与屏幕**：循迹（`APP_MODE_TRACK`）只能由菜单「开始运行」启动，运行期关屏且忽略遥控器全部命令；遥控（`APP_MODE_REMOTE`）左右目标来自遥控器上行帧（300 ms 有效帧 + ARM + 非 ESTOP 安全门、硬限幅 ±1.8 m/s）；定距跟随（`APP_MODE_HOLD`）按前方 ToF 距离闭环保持 150 mm，不依赖遥控帧（ESTOP 帧锁存零目标）；遥控/定距跟随运行期屏幕保持点亮显示「演示模式」运行页（10 Hz）；车端停在菜单时也响应遥控器模式请求；ToF 仅用于定距跟随位置环与演示页/遥测显示，循迹期间不轮询 ToF（进入循迹清缓存，遥测 ToF 报无效）。
- **待整定/实测**：`g_app_params` 默认速度/转向增益/转向差速限幅为 0，定距跟随 `hold_*` 为起点默认值（速度环、元素阈值、电磁幅值判据等非菜单参数默认值集中在 `app_params.c` 顶部 `APP_DEFAULT_*`），装车标定（方向表 `motor.c`/`encoder.c`、左右归属 `ctrl.c`）与实车整定待做；核心板桌面驱动实测通过（USART1 发送、IMU963RA 六轴与零偏、IPS200PRO INT→PB4 显示/参数菜单、encoder 单 FL 接口轮流 4 个编码器）；新板（方案 A）待重新打板与整机实测，旧板 v0.37 已开板（屏在同一组引脚可正常使用，无 NRF24/ToF 接口）。
- **硬件与调理**：主板方案 A PCB 工程 `docs/ProPrj_二级项目转接板_2026-12-25.epro2`（嘉立创 EDA Pro；Board1=主板，连接器 2.54 mm 间距，H17 与模块 P2 1:1）已完成改版，待打板与整机实测；电磁调理采用逐飞 OPM4A V3.3 四通道运放模块（3.3 V 供电，主板 LC_3V3 经 R5 10 Ω + C14/C8 10 µF + L3 磁珠 + C15 100 nF 滤波，详见 `docs/调理板设计方案.md`）。
- **范围约定（延后项）**：菜单/IDLE 使用屏幕与按键；遥控/定距跟随运行期显示运行页但不消费按键；速度环参数、转向 `err_limit/out_limit/dead`、定距跟随 `hold_*`、元素识别阈值与电磁幅值有效性阈值不进菜单/Flash，只改 `app_params.c` 默认值；圆环/直角弯识别与直道/弯道分级已实现初值（阈值默认在 `app_params.c`，待实车标定）；坡道识别、自动停车、接近开关驱动延后。
- **遥控器工程**：遥控器端固件已实现（`code/` 8 个模块：OLED 显示、摇杆 ADC、12 键扫描、NRF24 PTX + ACK payload 读取、32 字节协议帧编解码、多层菜单与模式请求、主循环 10/20/100 ms 时间片与急停/失联状态机），2026-12-26 全量构建 0 Error / 0 Warning（Code=32548 B、RO=4652 B、RW=12 B、ZI=3076 B，ROM ≈36.3 KB / 64 KB，RAM ≈3.0 KB / 20 KB）；协议与 CRC 主机测试对照 `docs/遥控器方案.md` 9.4 示例帧通过；遥控器板已实机烧录验证 OLED 显示、摇杆与按键交互（SWD 1 MHz）；车端 NRF24/ToF 与整机联调待做（见 `docs/遥控器方案.md`）。

## 文档索引

| 文档 | 内容 |
| --- | --- |
| `docs/二级项目整体方案规划.md` | 总体方案：选型、电气预算、引脚权威定义、控制策略、实施计划 |
| `docs/电磁检测方案.md` | 电磁检测与线圈：原理、线圈制作与谐振、系统扫描验收 |
| `docs/调理板设计方案.md` | 电磁调理（OPM4A V3.3 模块）：电路参数、电源、H17 接口、调试验收 |
| `docs/主板设计方案.md` | 主板画板规范：引脚总表、电源树、模块接口、评审清单 |
| `docs/软件配置方案.md` | 逐外设 CubeMX 配置参数、生成验证步骤、实测方法 |
| `docs/遥控器方案.md` | 遥控器工程（STM32F103C8T6）：硬件/CubeMX 配置、无线参数、多层菜单与模式请求、上下行协议与车端配合 |
| `docs/任务书缺口清单.md` | 24 级任务书与实施方案的要求缺口及补齐方向 |
| `docs/任务书/` | 24 级任务书及说明书模板、实施方案（只读参考） |
| `CLAUDE.md` | AI 协作速查（引脚、HAL 接口、工程陷阱） |
| `task_plan.md` / `findings.md` / `progress.md` | 跨会话计划、调研结论、阶段进度 |

## 目录结构

```text
CLAUDE.md / README.md                      # 工程入口与 AI 速查
task_plan.md / findings.md / progress.md   # 跨会话任务计划、调研结论、阶段进度
docs/                                      # 项目文档
├── ProPrj_二级项目转接板_2026-12-25.epro2  # 主板（转接板）PCB 工程（嘉立创 EDA Pro：Board1=主板方案 A，Board2=旧自绘调理板已弃用）
├── 二级项目整体方案规划.md                 # 总体方案（权威文档）
├── 电磁检测方案.md                         # 电磁检测与线圈
├── 调理板设计方案.md                       # 电磁调理（OPM4A V3.3 模块）电路、供电与接口
├── 主板设计方案.md                         # 主板画板规范
├── 软件配置方案.md                         # CubeMX 逐外设配置与实测方法
├── 遥控器方案.md                           # 遥控器硬件/CubeMX 配置、首版功能与无线协议
├── 任务书缺口清单.md                       # 24 级任务书/实施方案缺口与补齐方向
├── docx/                                   # md2docx.py（硬件方案 Word 生成脚本，按需运行输出到本目录）
├── 任务书/                                 # 24 级任务书与实施方案（只读参考）
├── 原理图和尺寸图/                         # 核心板原理图/机械尺寸/实物图、遥控器原理图、电磁运放模块原理图、底板尺寸图（外部资料，gitignore）
└── 图片/                                   # 模块接口截图（TB6612 / IPS200PRO / IMU963RA / ToF / NRF24L01+）、线圈安装图.svg（方案 C）
four-wheel-drive_electromagnetic_car/      # CubeMX 工程（Core 生成代码 / code 用户模块 / Drivers / MDK-ARM）
remote-controller/                         # 遥控器 CubeMX 工程（STM32F103C8T6）
├── remote-controller.ioc                  # CubeMX 配置（引脚/时钟/外设）
├── .clangd / compile_flags.txt            # clangd 配置（keil-clangd-setup 生成，勿删）
├── Core/Src|Inc/                          # CubeMX 生成代码
├── code/                                  # 用户模块（headline/oled_font/oled/key/joystick/proto/nrf24/app；app 内含多层菜单）
├── tools/gen_font.py                      # OLED 点阵字库生成脚本
├── Drivers/                               # HAL 库与 CMSIS（勿改）
└── MDK-ARM/                               # Keil 工程 remote-controller.uvprojx
龙哥开源/                                  # 课程参考实现（gitignore，不入库）
```

## 快速开始

环境：Keil MDK 5.33+（安装 STM32H7xx_DFP 与 STM32F1xx_DFP 器件包）、STM32CubeMX 6.17（改外设时用）、DAP-Link（SWD 烧录）。

1. 打开 `four-wheel-drive_electromagnetic_car/MDK-ARM/four-wheel-drive_electromagnetic_car.uvprojx`；
2. Build 编译，输出 `MDK-ARM/four-wheel-drive_electromagnetic_car/four-wheel-drive_electromagnetic_car.hex`（命令行构建命令与退出码判读见 `CLAUDE.md` 第三节）；
3. 烧录：XTARK 无线 DAP 直插核心板板载 8 针烧录口（SWD + 串口透传）；上电后屏显示启动页并进入参数菜单。

修改外设时用 STM32CubeMX 6.17 打开 `.ioc`，GENERATE CODE 后回 Keil 复查 MicroLIB、调试器与优化等级（会被重置）。

遥控器工程（`remote-controller/`）：Keil 打开 `remote-controller/MDK-ARM/remote-controller.uvprojx` 编译，输出 `remote-controller/MDK-ARM/remote-controller/remote-controller.hex`；经遥控器板载 H1 4 针 SWD 口（3V3/SWDIO/SWCLK/GND）用 DAP-Link 烧录；CubeMX 工程为 `remote-controller/remote-controller.ioc`，引脚表与逐项配置见 `docs/遥控器方案.md`。

## 实施顺序

按 `docs/二级项目整体方案规划.md` 第 7 节的阶段推进（完成判据见该节）：

1. **P1 组装与点亮**：采购、车体装配、工程编译下载，4 个轮子独立正反转可控；
2. **P2 闭环驱动**：编码器测速、速度环，阶跃响应无超调且稳态误差 < 5%；
3. **P3 电磁传感**：线圈制作/谐振调谐、OPM4A 调理模块接入调试、ADC 标定，4 通道幅值随横向位置单调变化；
4. **P4 循迹闭环**：转向环、差速分配、直角弯识别，直道循迹不脱线、直角弯不冲出；
5. **P5 全赛道调优**：坡道处理、圆环识别与全程联调，全赛道连续完成 3 圈无人工干预。

装车后按 `docs/软件配置方案.md` 第 6 节逐项实测，并完成 `motor.c`/`encoder.c` 方向表、`ctrl.c` 左右归属表、线圈通道接线（方案 C 安装与映射见 `docs/电磁检测方案.md` 3.4 节与 `docs/图片/线圈安装图.svg`）与速度/转向增益整定。

## 注意事项

- 引脚分配以 `docs/二级项目整体方案规划.md` 3.3 节为准；方案 A：屏用 SPI1（PB3/PB5 引脚不变，SCK/MOSI 预留 33 Ω 串阻），nRF24 用 SPI3（PC10=SCK/PC11=MISO/PC12=MOSI、PA15=CSN、PB0=CE、PC0=IRQ；**TF 卡座禁用**，不得插卡），前向 JH-dT2510-I2C ToF（VL53L3CX/VI5300 兼容）用 J8 XH2.54 6P（1=VIN=**5 V**、2=GND、3=SCL、4=SDA、5=GPIO1、6=XSHUT，与模块 1:1），模块 SCL/SDA 为 5 V 域经主板 I2C 电平转换接 PB10/PB11，GPIO1=PC1、XSHUT=PA8 直连（模块内 10 kΩ 上拉，主板不加下拉）；NRF24 仅 3.3 V 供电；板载 W25Q64 不使用（PB6 若引出加 10 kΩ 上拉）；接口图片见 `docs/图片/`；
- 编码器必须 3.3 V 供电（PA7 仅 3.3 V 耐受）；MG310P20 GMR 500 线模块到货先确认供电/输出 3.3 V 兼容，PH2.0 6P 线序用万用表核对；MG310 机械上需 25 mm 支架与 3 mm D 型轮毂，65 mm 轮已定，复核离地间隙与线圈高度；
- 屏 INT 接核心板 PB4（GPIO 输入上拉，轮询通讯就绪，不使能 EXTI）；驱动每包前等待 INT 高（300 ms 超时返回失败，见 `docs/软件配置方案.md` 3.5 节）；蜂鸣器本版不配置（PE8 预留）；
- 调试串口 USART1（115200 8N1，经无线 DAP 虚拟串口）：PC 端 VOFA+ 选 JustFloat 引擎、8 通道、Δt=10 ms（当前电磁元素标定通道（方案 C）：CH0–CH3 四路归一化（CH0 左·左右向、CH1 左·前后向、CH2 右·前后向、CH3 右·左右向；CH1+CH2 即元素对占比）、CH4 横偏、CH5 陀螺 z、CH6 当前元素、CH7 元素累计转角）；波形在进入运行模式（菜单选开始运行 → 循迹，或模式选择子页 → 遥控模式/定距跟随）后发送，菜单期间不发送；串口只作调试输出，只发 JustFloat 帧（不回显文本，不混日志），不接收命令；调参走阻塞菜单；
- 参数菜单中的 6 个参数（直道/弯道速度（m/s float）、转向 KP/KP2/KD/KD2）可保存到内部 Flash 末尾 16 KB 追加日志（512 槽 × 32 B，version=4），掉电保持；重新下载固件会擦除整个 128 KB Sector 0（含参数日志）；速度页 0.01 m/s 步进、两位小数显示（计算不舍入，不设上限），转向增益不设限；全部参数（含速度环、转向限幅/死区、定距跟随 `hold_*`、电磁幅值判据、元素阈值）的字段/默认值/单位/菜单与 Flash 归属见 `docs/二级项目整体方案规划.md` 5.5；
- 装车方向/左右标定：编码器计数方向在 `encoder.c` 的 `s_encoder_dir[4]`、电机驱动方向在 `motor.c` 的 `s_motor_dir[4]`（±1 手动改）；控制层 `ctrl.c` 只保留左右归属 `s_wheel_side[4]`；当前默认速度与转向增益/差速限幅为 0，整定前小车不会运动；速度环参数、转向 `err_limit/out_limit/dead`、定距跟随 `hold_*`、元素识别阈值与电磁幅值有效性阈值改 `app_params.c` 默认值；
- 屏幕为发车必需外设：菜单/IDLE 态使用屏幕与按键；循迹运行期关闭背光、不刷新屏幕、不使用按键且不接受遥控器命令；遥控/定距跟随运行期保持屏幕点亮并显示「演示模式」运行页（约 10 Hz 刷新，不消费按键）；选“开始运行”先关屏并延时约 1 s 再放行控制（循迹），基础目标 m/s 从 0 按物理加速度步进缓启动（起步 1.0、运行加速 2.05、减速 5.14 m/s²，每 5 ms 增量 0.005/0.01025/0.0257 m/s）；陀螺零偏为 `imu963ra.c` 的 `IMU963RA_GYRO_BIAS_X/Y/Z_DPS` 常量；
- 遥控器工程（`remote-controller/`，STM32F103C8T6）：无 UART（PA9/PA10 空置），调试走 SWD 或 OLED（SSD1306，I2C1 重映射 PB8/PB9，400 kHz，7 位地址 0x3C）；12 个按键（K1–K12）低有效且板载无外部上拉，必须启用内部上拉；K11 开关多层菜单（主菜单模式选择/速度上限/返回驾驶，模式子页遥控模式/定距跟随），菜单内 K1 上/K2 下/K3 确认/K4 返回，K5/K6 速度上限 ±，K12 急停（全页面有效）；PB11=CE 初始 Low、PB12=CSN 初始 High；nRF24 由 SPI2（9 MHz，Mode 0，软件 NSS）驱动，无线参数必须与车端 `code/nrf24.h` 一致（信道 76、1 Mbps 0 dBm、5 字节地址 `CAR01`、32 字节静态负载，上行偏移 14 `mode_req`、下行偏移 21 `mode`（协议 version 0x02，遥测速度字段为 float m/s）），详见 `docs/遥控器方案.md`；
- VS Code + clangd：工程根已生成 `.clangd` 与 `compile_flags.txt`（由 `.uvprojx` 生成，含 `code` 与 `code/vl53l3cx` 路径）；改宏或 include 路径后重跑 `keil-clangd-setup`，诊断未刷新时执行 `clangd: Restart language server`。
