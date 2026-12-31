# 阶段进度记录

> 每次阶段结束追加「目标 / 已完成 / 剩余」。本文件保留过程历史（按日期合并）；项目文档只留当前事实。

## 2026-12-14

- 首次核对 CubeMX 配置与方案：确认引脚无冲突，列出 12 项待修正项（ADC 扫描与采样、PLL2、SPI 分频、GPIO 上拉/初始电平/速度、TIM2、编码器滤波）；串口由 LPUART1 改回 USART1（PA9/PA10，115200 8N1）。

## 2026-12-16

- 时钟树恢复 480 MHz（VOS0、FLASH_LATENCY_4、AHB/APB 全 /2），删 TIM2，重配 ADC 四 Rank 64.5 cycles、编码器滤波 3、GPIO、USART1 NVIC。SPI 时钟定案：PLL1Q 480 MHz 触发时钟树红色（SPI123 上限 200 MHz），改 PLL3 M=5/N=48/P=4 → PLL3P 60 MHz，SPI2 /8=7.5 MHz。生成并 Keil 编译 0 Error / 0 Warning。
- 文档同步与去历史化，建立三文件并移至项目根，新建 `docs/`（方案规划、主板设计方案、软件配置方案等迁入，术语“底板”改“主板”），两次 git 提交（外设最终配置与生成代码；文档同步与目录重组）。
- 建立 `code/` 模块框架：`headline.h` 聚合 + 17 个模块（`app`/`isr`/`uart`/`key`/`app_params`/`screen`/`ctrl`/`pid`/`em_track`/`motor`/`encoder`/`vofa`/`ips200pro`/`imu963ra` 等），合并 `ctrl_speed`/`ctrl_steer` → `ctrl`、`menu` → `screen`，共 29 文件；挂入 Keil `code` 组与 IncludePath 并编译通过。
- `keil-clangd-setup` 生成 `.clangd` / `compile_flags.txt`；`app_init` 初始化序列实现并接入 `main.c`（`headline.h` include 加 `// IWYU pragma: export`），Keil 0 Error / 0 Warning。

## 2026-12-17

- 调度口径调整（用户决策）：TIM6 5 ms（200 Hz），速度环 5 ms、转向环 10 ms；采样/解算/闭环全部在 TIM6 中断内直做（软件触发 ADC 轮询，不用 DMA）；双 PD 转向（横偏 + 陀螺 z）；`pid` 换知识库三形式模块；`app_params` 扩展双PD 参数；`isr.c` 落 5 ms/10 ms 调度，`app_main` 慢任务接入 `main.c`。
- 按键扫描改 10 ms 时间片（`HAL_GetTick` 非阻塞）；文档去除物理位置/轴向预设并补装车标定项；代码可读性审查（命名常量、注释）；速度环改增量式 PID，`key` 换知识库按键状态机。
- 移植 IPS200PRO 协议屏驱动：先写接口子集（阻塞 SPI 发送、8 字节小端头、PAGE/LABEL/TABLE/WAVEFORM 等），后补齐全部可移植写接口（METER/CLOCK/PROGRESS_BAR/CALENDAR/IMAGE/CONTAINER 等；CRC 默认关；UTF-8、16 号字；修正 `vsnprintf` 返回值越界）；`screen.c` 自检页。
- USART1 + VOFA JustFloat：TX 512 B 环形缓冲 + `HAL_UART_Transmit_IT`，8 通道 @100 Hz 占约 31% 带宽；整帧空间不足丢弃；`CtrlDebug` 诊断快照；串口只发 JustFloat（当时含文本行 `stop`，后删除）。
- 主板/调理方案多轮定案：电源改用 TB6612 模块 J3 的 5 V/3.3 V；主板精简接口章节；调理供电口径多次调整后拆分 `docs/调理板设计方案.md`；连接器定 XH2.54 6P、线圈直焊；补参考实现原理图示例；输入 RC 按 B1 口径；TB6612 直焊主板背面、IMU 改排母、按键加 RC 滤波；三份硬件方案 Word 由脚本导出（后改为按需运行 `md2docx.py`）。
- 跨文档口径核对与同步；上述各阶段同步 `docs/`、`AGENTS.md`、`README.md` 与三文件。

## 2026-12-18

- 驱动实现：IMU963RA 六轴（SPI2 7.5 MHz、软件 CS；WHO_AM_I 接受 0x6B/0x6C；不移植磁力计）；四路编码器驱动（初版按当时选型 60000 计数/轮，后改 MG513 霍尔 13 ppr 原始计数）；电磁四通道采样与差和比解算；TB6612 四路驱动（`motor_set_pwm` 带符号 CCR，±12750=85%）；PWM 改 16 kHz（TIM1 ARR=14999，避开 20 kHz 信号）。
- 全面审查精简防御；速度/输出量纲统一（m/s 目标 → 计数反馈 → PWM 比较值）；参数菜单与内部 Flash 追加日志（W25Q64 与 STBY/编码器/按键引脚冲突不可用，改用内部 Flash 末尾 16 KB，`.ramfunc` 放 AXI SRAM，自定义 scatter IROM 0x1C000）。
- 审查修复：`em_track.c` 原用 `HAL_ADC_PollForConversion` 在 TIM6 内 SysTick 超时不生效，改为有界自旋等 EOC/EOS 并保持 ADC 使能；参数记录压到 32 B（8 B 头 + 6 float）× 512 槽；ADC 采样改与转向环同拍 10 ms、每周期 5 轮去极值平均、失效清横偏并置无效；停车改为只停控制/PWM（编码器与电磁采样继续）、删除位置式 PID、菜单增传感器数据只读页、持久化字段用指针表直接引用 `g_app_params`。
- `imu963ra.c` 改 SPI2 寄存器有界轮询（不依赖 SysTick，可在 TIM6 调用）；菜单移入主循环（后在 IDLE 阻塞调用）；`ctrl` 控制环实现：四轮增量式速度 PID + 双PD 转向 + 元素状态机首版（直道↔直角弯）+ 基础速度步进 + 电磁失效降速 + 堵转降额（后删）+ 方向/左右标定表。
- 屏幕改发车必需外设（失败进 `Error_Handler()`）、发车关背光、VOFA 仅在运行态发送；IMU 陀螺零偏先做 3 s 静止采样后改手动编译期常量；选开始运行后延时 1 s 再放行；基础速度步进拆三档（起步/运行加速/减速）。
- 速度单位随后（12-19）改为脉冲/5 ms 并整数化（后被 12-19 下半天 m/s 口径取代，过程见下）；方向与左右标定表归位（`s_motor_dir`/`s_encoder_dir` 在驱动、`s_wheel_side` 在 `ctrl.c`）；菜单按键快照、串口清空等边缘项处理。

## 2026-12-19

- 电机方案改轮趣 MG310P20 GMR 500 线（先改文档），用户称重后定 65 mm 轮（车模+电机 511 g + 轮 142 g = 653 g；20° 坡余量约 0.68 kg；85 mm 弃用）。
- 固件同步 MG310P20 + 65 mm 轮 + 真实速度 m/s：编码器 40818 计数/轮（1 计数/5 ms ≈ 0.0010006 m/s）；`ctrl` 目标/反馈/差速/加速度全改 m/s float（三档物理加速度 1.0/2.05/5.14 m/s²）；`app_params` 两速度直接存 float，Flash version=4；菜单 0.01 m/s 步进、两位小数、不设上限；传感器页显示 m/s 与原始计数。
- 首版范围约定同步文档与注释：屏幕/按键只在菜单/IDLE；速度环参数、转向限幅/死区等不进菜单/Flash 只改 `app_params.c` 默认值；圆环/坡道、自动停车、接近开关延后（元素识别后续已补充实现）。

## 2026-12-20

- 实机确认 IPS200PRO 白屏根因：原驱动未等 INT（通讯就绪要求高电平才可发数据），上电连发约 18 包被屏忙丢弃。改 INT 握手：INT 接 PB4（GPIO 输入上拉、不使能 EXTI、轮询），`ips200pro.c` 每包前等 INT 高（300 ms 超时返回 false），移除固定包间延时。
- 桌面驱动测试通过（USART1 发送、IMU963RA 六轴与零偏、IPS200PRO 显示/参数菜单、encoder 单 FL 接口轮流 4 个编码器）；删除临时 `bench_test` 代码回归正式固件；CubeMX 重新生成把 uvprojx IROM 显示 size 重置为 0x20000，已恢复 0x1C000（自定义 scatter 保留）。

## 2026-12-24

- 移除控制层堵转判断（用户确认无堵转风险）；消除 `code/` 全部三目运算（含 `vl53l3cx` 与 `md2docx.py`），`motor_set_pwm` 改 `int32_t` PWM 比较值，`ctrl` 浮点 PID 输出取整后送驱动。
- 新建 `remote-controller/` CubeMX 工程（STM32F103C8T6，HSE 8 MHz×9=72 MHz；ADC1 PA0–PA3 4 Rank 55.5 cycles + DMA1_Ch1 Circular；SPI2 9 MHz Mode 0 软件 NSS，CE=PB11/CSN=PB12/IRQ=PA8；I2C1 重映射 PB8/PB9 400 kHz，OLED 0x3C；12 键内部上拉）。修正 CubeMX 默认 4 项：按键输入浮空、CSN 初始 Low、I2C1 100 kHz、DMA1 中断开启。
- 遥控器功能与协议定稿：左 Y 油门 / 左 X 转向 / 右 X 自转（后于 12-25 改左摇杆极坐标混控），速度上限默认 0.50 m/s、50 mm/s 步进、0–1800 mm/s；32 字节静态负载，上行 50 Hz 控制帧、下行遥测走 nRF24 ACK payload；CRC-16/CCITT-FALSE、小端；`mode_req` / `mode` 使用保留区。文档合并（遥控器两篇合并为 `docs/遥控器方案.md`）、删除生成 docx 并加入 gitignore、清空 `.tmp`、压缩 `task_plan.md`/`findings.md`。
- 遥控器端首版固件：`code/` 8 模块（`headline`/`oled_font`/`oled`/`key`/`joystick`/`proto`/`nrf24`/`app`）、`tools/gen_font.py` 生成 OLED 点阵（ASCII 7×12 + 汉字 12×12）、主循环无中断 10/20/100 ms 时间片、失联判据 500 ms、外设失败每 1 s 重试；主机测试 15 项全 PASS；Keil 0 Error / 0 Warning；生成 clangd 配置。

## 2026-12-25

- 遥控器：速度上限按键改 K5/K6；SWD 实测发现 CMSIS-DAP 10 MHz 读回非法 IDCODE `0x13200467`，降 1 MHz 正常识别 `0x1BA01477`；失联时 OLED 照常显示（显示目标与发送目标分离）；摇杆中心死区 ±0.05、外围无死区，归一化改按每轴实测端点 `JOYSTICK_*_RAW_MIN/MAX`；左摇杆改极坐标混控（斜推 = 斜前/斜后行进：外轮保持油门、内轮 ×(1−|xt|) 减速不反转，横向剩余转原地转），右摇杆 X 自转叠加。
- 车端三模式（用户确定）：`AppMode` IDLE/TRACK/REMOTE/HOLD（定距跟随为命名）；新增 `proto.[ch]`（上行解析/下行遥测/CRC，偏移 14 `mode_req`、偏移 15 `mode`（后由协议 v2 改为偏移 21））与 `tof_hold.[ch]`（位置环纯函数 `v=kp·e_m−kd·v_实测`，死区外去死区宽度，限幅 0.30 m/s，参数 `hold_*` 不进菜单/Flash）；`ctrl` 增 `ctrl_set_external_target()`（硬限幅 ±1.80 m/s）；`nrf24` 增 `EN_ACK_PAY` 与 `nrf24_load_ack_payload()`。
- 车端 `app` 改模式状态机与 `app_radio_poll`/`app_menu_poll`/`app_tof_poll`/`app_hold_control_tick`/`app_screen_refresh`；`screen` 主菜单增「模式选择」子页与演示运行页；TRACK 关屏、忽略遥控命令、无软退出；REMOTE 安全门 300 ms + ARM=1 + ESTOP=0；HOLD 不依赖遥控帧、ESTOP 锁存。
- 遥控器多层菜单（主菜单/模式选择/速度上限，K11 开关、K1–K4 导航、K5/K6 上限、K12 急停），37 汉字字库，模式请求重复至遥测匹配或 1.5 s 超时；驾驶界面行 0 显示车端模式 + 状态。
- 验证：主机 gcc 测试 `proto`（两端）与 `tof_hold` 全 PASS；两端 Keil 全量构建 0 Error / 0 Warning。
- 主板 PCB 工程检查（`ProPrj_二级项目转接板_2026-12-25.epro2`：连接器间距修为 2.54 mm、H17 与 OPM4A V3.3 模块 P2 1:1、LC_3V3 滤波）；`docs/调理板设计方案.md` 改写为 OPM4A V3.3 模块方案，文档同步；旧硬件文件归档后按指示删除。

## 2026-12-26

- 电磁线圈改方案 C（用户选定）：外侧左右向一对 CH0/CH3 循迹（`err=(CH0−CH3)/track_sum`）、内侧前后向一对 CH1/CH2 元素（`element_ratio=(CH1+CH2)/sum` 触发元素候选）；`em_track` 通道宏与特征、`ctrl` 元素状态机（元素占比迟滞 + 陀螺累计转角升格圆环/出环）、`app_params` 参数、安装图 `docs/图片/线圈安装图.svg` 同步；Keil 构建 0 Error / 0 Warning。
- 后续提交（对应 git）：参数集中到 `app_params.c` 的 `APP_DEFAULT_*`；元素识别扩展与串口仅调试输出（删文本命令接收）；协议 v2 遥测速度字段改 float m/s（下行 `mode` 偏移改为 21、version 0x02）；三模式共用统一目标斜坡与速度环（`ctrl_speed_update()`/`ctrl_step_base()` 支持正负目标与过零换向）；循迹期间停止轮询 ToF 并清缓存（遥测 ToF 报无效）。
- 文档全面去重精简（用户确认：去重+分档、三文件压缩保留、删版本行）：`AGENTS.md` 退化为速查与指针（30.3k → 约 17k 字），`README.md` 去重（9.2k → 约 2.5k 字），`docs/` 七篇删版本状态行、删跨文档重复与超长行（整体方案、软件配置、主板、遥控器为重写主体），`task_plan.md` 阶段表合并为里程碑，`progress.md` 按日期合并，`findings.md` 去重并修正过时条目（构建基线、协议版本/偏移）。
- 速度环输出限幅改占空比比例：`APP_DEFAULT_SPEED_OUT_LIMIT` 12750.0f → 0.85f；速度 PID 输出量纲改占空比比例，`ctrl_drive_wheels()` 乘 `MOTOR_PWM_PERIOD`（15000）转 CCR（`motor.h` 新增；驱动硬限幅 `MOTOR_PWM_MAX` 12750 保留）；文档同步。
- 位置式 PID 回迁 `pid.c`（`pid_pos_t` + `pid_pos_init/reset/calc(err, d_measure)`，带 `kd2` 测量值微分与抗饱和）；`tof_hold.c` 改用 `pid_pos_calc` 并新增 `tof_hold_init()`（`app_init` 与进入 HOLD 时重载 `hold_*` 并复位）；主机 gcc 对旧实现逐点等价测试与位置式 PID 单项测试 ALL PASS；Keil 0 Error / 0 Warning（Code=77732 B）；文档同步。
- 线圈方案 C 朝向按实物更正（用户确认）：外侧 CH0/CH3 为前后向（±65 mm）做元素、中间 CH1/CH2 为左右向（±22 mm）做循迹；`em_track.h/.c` 通道宏与注释、`app.c` VOFA 通道说明、`ctrl.c` 单调区注释、`docs/`（电磁检测、整体方案、主板、调理板、任务书缺口清单、线圈安装图 SVG）、`AGENTS.md`、`findings.md` 同步；记录中间循迹对 ±22 mm 单调区约 ±7.8 cm、最大 |err|≈0.28（待实车重标阈值与转向增益）；Keil 构建 0 Error / 0 Warning。

## 2026-12-27

- 硬件模块桌面直连测试（核心板，不接主板）：
  - ToF（JH-dT2510-I2C，VL53L3CX）：新增 `code/tof_test.c/.h` 串口测试模式（115200，打印各目标原始 distance/status、最近有效距离、5 帧滑动平均，支持 `TOF_TEST_CAL_MM` 上电 offset 校准），`tof.h` 的 `TofResult` 增加原始目标字段，`tof.c` 增加 `tof_offset_calibrate()`；实测初始化/测距正常，多目标/单目标输出正常；5/10/15 cm 固定偏大约 +30 mm，`VL53L3CX_OffsetCalibration(140 mm)` 校准流程验证可行（结果写器件当前配置，XSHUT 复位/掉电丢失，正式补偿待装车重标）。
  - NRF24L01+ 接收（SPI3：PC10/PC11/PC12、CSN=PA15、CE=PB0，模块 3.3 V 供电、TF 卡座不插卡）：新增 `code/nrf24_test.c/.h` 测试模式（解析打印遥控器上行控制帧、非法帧 HEX、回 ACK 遥测 mode=IDLE）；原 HAL SPI 阻塞接口初始化失败（RF_CH=0x06、STATUS=0x1C），定位为 PC10 板载 10 kΩ 上拉 + HAL 每次传输关闭 SPI 导致 CSN 低期间 SCK 多边沿移位错位；`nrf24.c` 改寄存器级 SPI（使能 SPI→CSN 低→传输→CSN 高→关 SPI）后正常；遥控器板重烧协议 v2 固件后 50 Hz 控制帧正常解析；Software SPI 诊断代码已清理。
- 测试模式开关 `TOF_TEST_ENABLE`/`NRF24_TEST_ENABLE` 恢复为 0，`TOF_TEST_CAL_MM` 恢复 0；车端全量重建 0 Error / 0 Warning（Code=77372 B、RO=1272 B、RW=60 B、ZI=16416 B；ROM ≈76.9 KB / 128 KB，占 112 KB IROM 68.6%；RAM ≈16.1 KB）。
- 文档同步：`AGENTS.md`、`README.md`、`docs/软件配置方案.md`、`docs/二级项目整体方案规划.md`、`docs/遥控器方案.md`、`task_plan.md`、`findings.md`；确认 `D:\下载` 商家资料中 TTL 转 NRF24 模块与 STC15 例程为另一套产品，参数不兼容，不照搬。
- 按用户要求删除临时测试代码：移除 `code/tof_test.c/.h`、`code/nrf24_test.c/.h`、`app.c` 测试模式分支、`headline.h` 对应 include、Keil 工程文件条目，以及 `tof.c/.h` 中测试专用接口（`TofResult` 原始目标字段、`tof_offset_calibrate()`）；保留 `nrf24.c` 寄存器级 SPI 修复。全量重建 0 Error / 0 Warning（Code=77332 B、RO=1272 B、RW=60 B、ZI=16416 B；ROM ≈76.8 KB / 128 KB，占 112 KB IROM 68.6%；RAM ≈16.1 KB）。
