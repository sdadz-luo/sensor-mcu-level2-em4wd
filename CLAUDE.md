# CLAUDE.md

本项目是测控二级项目（传感器与单片机应用综合实践）的电磁循迹四驱小车固件工程。本文件面向 AI 协作者：动手前先读这里，再按需读 `docs/二级项目整体方案规划.md`。

## 一、项目速览

| 项       | 值                                                                     |
| -------- | ---------------------------------------------------------------------- |
| 目标     | 四驱电磁循迹小车，跑 PVC 赛道（含圆环、坡道、直角弯）                   |
| 主控     | STM32H750VBT6 核心板（鹿小班 LXB750VB-P1，480 MHz，128 KB Flash / 1 MB RAM）  |
| 库       | STM32CubeH7 HAL V1.13.1，CubeMX 6.17 生成工程                           |
| 驱动     | TB6612 四路版（2 片 TB6612FNG，每路 1.2A 连续 / 3.2A 峰值）             |
| 电机     | 轮趣科技 MG513P30 12V 4W 1:30 + 霍尔 13 ppr 编码器 ×4，85mm 轮          |
| 外设     | IMU963RA（SPI2，7.5 MHz）、逐飞 IPS200PRO 2.0 寸协议屏（SPI3，30 MHz，不用 INT）、五向按键、USART1 调试串口 |
| 时钟     | SYSCLK 480 MHz（VOS0）；PLL2P 40 MHz → ADC；PLL3P 60 MHz → SPI123；TIM1/TIM6 定时器时钟 240 MHz |
| 速度基线 | 空载 366 rpm ≈ 1.63 m/s；额定 293 rpm ≈ 1.30 m/s；车重目标 ≤ 1.5 kg     |
| 当前状态 | CubeMX 外设配置完成；`code/` 14 模块框架已挂入 Keil 并编译通过，`app_init` / `app_main` 已接入 `main.c`，TIM6 5 ms 节拍调度（`isr.c`）、主循环时间片调度（按键 10 ms / 屏幕 20 Hz / 串口调试 100 Hz）与双PD 参数框架已落（按键扫描、IPS200PRO 协议屏驱动全部写接口与最小自检界面、USART1 中断环形缓冲收发与 VOFA+ JustFloat 波形/`stop` 停车命令、IMU963RA 六轴驱动、四路编码器计数驱动（霍尔 13 ppr，原始计数增量）、电磁四通道采样与横偏解算、TB6612 四路电机驱动、主循环参数菜单（上电锁存停车进入、串口 stop 后自动返回，含直道/弯道速度 + 转向 KP/KP2/KD/KD2 + 传感器数据只读页）与内部 Flash 追加日志保存已实现；`ctrl` 控制环仍为占位（仅停车锁存/诊断快照），正式仪表盘待实现）；2026-12-18 构建 0 Error / 0 Warning（Code=70008 B、RO=1516 B、RW=16 B、ZI=6132 B ≈ 69.8 KB Flash）；主板已开板（引脚固定），待硬件实测 |

**单一事实源**：硬件选型、电气预算、控制策略、实施计划以 `docs/二级项目整体方案规划.md` 为准；电磁检测与线圈（原理、线圈制作安装、系统验收）以 `docs/电磁检测方案.md` 为准；调理板（电路、BOM、电源、接口、逐级调试）以 `docs/调理板设计方案.md` 为准。本文件只放 AI 协作必需的速查信息，不重复细节。

## 二、目录结构

```text
CLAUDE.md / README.md                      # 工程入口与 AI 速查
task_plan.md / findings.md / progress.md   # 跨会话计划、调研结论、阶段进度
docs/                                      # 项目文档
├── 二级项目整体方案规划.md                 # 总体方案（权威文档）
├── 电磁检测方案.md                         # 电磁检测专项：原理/线圈制作/系统验收
├── 调理板设计方案.md                       # 调理板专项：电路/BOM/电源/接口/调试
├── 主板设计方案.md                         # 主板画板规范：引脚总表/电源树/模块接口/评审清单
├── 软件配置方案.md                         # CubeMX 逐外设配置参数、验证步骤与实测方法
├── 任务书缺口清单.md                       # 任务书要求缺口与补齐方向
└── 图片/                                   # 模块接口截图（TB6612 / IPS200PRO / IMU963RA）
four-wheel-drive_electromagnetic_car/      # CubeMX 工程
├── four-wheel-drive_electromagnetic_car.ioc   # CubeMX 配置（引脚/时钟/外设）
├── .clangd / compile_flags.txt   # VS Code clangd 配置（由 uvprojx 经 keil-clangd-setup 生成，勿删）
├── Core/Src|Inc/           # CubeMX 生成代码（保持生成状态）
├── code/                   # 用户模块（headline.h 聚合；app/isr/imu963ra/ips200pro/motor/encoder/em_track/pid/ctrl/app_params/key/screen/uart/vofa）
├── Drivers/                # HAL 库（勿改）
└── MDK-ARM/                # Keil 工程 four-wheel-drive_electromagnetic_car.uvprojx
龙哥开源/                   # 课程参考实现（G431 + HAL），已 gitignore，不入库
```

## 三、构建与烧录

| 项       | 值                                                                                |
| -------- | --------------------------------------------------------------------------------- |
| 配置     | STM32CubeMX 6.17 打开 `.ioc`，改动后 GENERATE CODE                                 |
| IDE      | Keil MDK 5.33+，工程 `MDK-ARM/four-wheel-drive_electromagnetic_car.uvprojx`        |
| 编辑器   | VS Code + clangd：使用工程根 `.clangd`、`compile_flags.txt`（由 `.uvprojx` 生成，含 `code` 路径） |
| 输出     | `MDK-ARM/four-wheel-drive_electromagnetic_car/four-wheel-drive_electromagnetic_car.hex` |
| 烧录     | DAP-Link（SWD），Keil 下载算法用 STM32H7xx_DFP 自带                                 |
| 命令行构建 | `D:/keil5/UV4/UV4.exe -b "four-wheel-drive_electromagnetic_car/MDK-ARM/four-wheel-drive_electromagnetic_car.uvprojx" -j0 -o "D:/project/STM32/Level2Project-Electromagnetic_Line-following_4WD_Car/.tmp/keil_build.log"`（在项目根目录执行；`-r` 全量重建）。**编译验证一律走这条命令，必须带 `-j0`**（后台执行、不弹窗）；`-o` 日志须用绝对路径；退出码 `0` 无错无警、`1` 仅警告、`2` 有错，详情读日志 |
| 体积     | 2026-12-18 构建：Code=70008 B、RO=1516 B、RW=16 B、ZI=6132 B（Flash ≈69.8 KB / 128 KB = 55%；IROM1 限 112 KB，末尾 16 KB 为参数日志区） |
| 新增文件 | 放 `code/`，`.c` 只 include `headline.h`；在 Keil 工程 `code` 组添加、IncludePath 末尾追加 `../code`，否则不参与编译 |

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
| 电磁 ADC ×4（ADC1） | PA2/PA3/PA4/PA5（INP14/15/18/19） |
| IMU（SPI2，IMU963RA，7.5 MHz） | PB12(CS)/PB13(SCK)/PB14(MISO)/PB15(MOSI) |
| 调试串口 USART1（唯一，走核心板烧录口） | PA9(TX)/PA10(RX) |
| STBY | PD11（两片 TB6612 并联） |
| 五向按键 | PE2–PE5（上/下/左/右，输入上拉） |
| IPS200PRO 屏（SPI3 只发送，30 MHz） | PB3(SCK)/PB5(MOSI)/PE10(CS)/PE12(RST)；不用 INT |
| 蜂鸣器 | 本版不配置（PE8 预留，未分配） |
| 5 ms 时基（200 Hz） | TIM6（内部；速度环 5 ms，转向环 10 ms） |

- 核心板：鹿小班 LXB750VB-P1，板载 8 针烧录口（5V/GND/DIO/CLK/3V3/RST/TXD/RXD），XTARK 无线 DAP 直插；主板不引烧录/串口
- TB6612 接法：每电机 1 路 PWM + 2 路 GPIO（AIN1/AIN2）；STBY 并联到 PD11 拉高
- 编码器 3.3V 供电，直连 MCU IO；内部上拉已启用（PA7 仅 3.3V 耐受，必须 3.3V 供电）
- PA13/PA14 走核心板 SWD 烧录口，不可占用；PA9/PA10 被烧录口串口占用，主板不可他用
- PB4 未分配（屏 INT 不接）；驱动已跳过 INT 等待，硬件到货实测确认（见 `docs/软件配置方案.md` 第 8 节）
- 所有模块物理位置与朝向装车后确定：FL/FR/BL/BR 为板级逻辑通道名，电磁通道↔线圈位置/极性、IMU 安装轴/符号、车轮正方向均装车后标定写入 `app_params`，代码不预设物理摆放

## 五、HAL 关键接口与工程约定

- 编码器：`HAL_TIM_Encoder_Start(&htim, TIM_CHANNEL_ALL)`；`__HAL_TIM_GET_COUNTER(&htim)` 读计数；`encoder_get_delta()` 返回 5 ms 原始计数增量（霍尔 13 ppr，1560 计数/车轮转，满速约 48 计数/5 ms）
- PWM：16 kHz（TIM1 ARR=14999、PSC=0）；`HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_x)`；`__HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_x, ccr)`；启动 PWM 前调用 `__HAL_TIM_ENABLE_OCxPRELOAD(&htim1, TIM_CHANNEL_1..4)`（H7 HAL 无 CubeMX 开关）；`motor_set_pwm()` 接收带符号 CCR 比较值，驱动内限幅 ±12750（85% 占空比）
- 速度量纲：车体目标速度以 m/s 设置，控制层按 `1 m/s ≈ 29.21 计数/5 ms`（`CTRL_COUNTS_PER_MPS`）换算为原始计数后做速度环 PID；PID 输出直接为 PWM 比较值（±12750），不再限 ±1
- ADC：初始化 `HAL_ADCEx_Calibration_Start(&hadc1, ADC_CALIB_OFFSET_LINEARITY, ADC_SINGLE_ENDED)`（16 位、4 Rank 扫描、64.5 cycles）后 `HAL_ADC_Start` 使能并保持 ADC 使能；TIM6 每 2 拍（10 ms，100 Hz，与转向环同拍）中断内 `em_track_update()` 连续 5 轮 `HAL_ADC_Start` 重启规则组转换 → 逐 Rank 有界自旋等 `ADC_FLAG_EOC` → `HAL_ADC_GetValue`，4 Rank 读完自旋等 `ADC_FLAG_EOS` 确认序列结束 → 逐通道去极值平均（去 1 最大/1 最小，剩余 3 次均值）；不调用 `HAL_ADC_PollForConversion`/`HAL_ADC_Stop`（`HAL_GetTick` 超时在优先级 0 的 TIM6 中断里不推进）；误差 `(A-B)/(A+B)` 单端非负、天然落在 [-1,1]，总幅值 0 返回 0；停车锁存期间 TIM6 保持 `encoder_update()`/`em_track_update()` 采样，仅跳过 `ctrl_steer_update()` 与速度 PID 计算并输出 PWM 0；任一轮失败清横偏并置无效（`em_track_is_valid()`）；`em_track_get_raw()` 返回滤波后预归一化值；不用 DMA
- 串口：USART1（115200 8N1）用中断 + 环形缓冲非阻塞收发（`code/uart.c`，`HAL_UART_Transmit_IT` / `HAL_UART_Receive_IT`，TX 512 B / RX 128 B，未用 DMA）；`vofa_send` 在发送空间不足时整帧丢弃；发送方向只允许 JustFloat 帧，不得混入文本回显/日志；PC 端命令只识别文本行 `stop`（停车并触发自动进入参数菜单），调参走屏幕菜单
- 参数保存：`app_params.c` 用内部 Flash 末尾 16 KB 追加日志（运行期只编程不擦除，512 槽 × 32 B，每个槽 1 个 Flash word，magic/version/seq/CRC32 + 两速度/转向 KP/KP2/KD/KD2 共 6 个 float）；Flash word 编程函数在 `.ramfunc`（AXI SRAM）执行，H7 单 bank 不能在 Flash 取指时编程；仅掉电保持——重新下载固件会擦除整个 128 KB Sector 0（含参数日志），参数会丢失
- 屏幕菜单：`app_init` 仅在 `ips200pro_init()` 成功后调用 `screen_init()`；屏幕可用时置停车锁存（上电先停在菜单）。主循环 `app_main` 检测 `ctrl_is_stopped() && screen_is_ready()` 时调用阻塞式 `screen_menu()`，串口 `stop` 停车后同样自动回到菜单；页面/标签只创建一次并复用。菜单期间 TIM6 已运行（编码器/电磁采样继续，转向与速度 PID 跳过并输出 PWM 0），主菜单含开始运行/速度参数/转向环参数/传感器数据/系统（系统页可保存参数/恢复默认，传感器数据页只读显示编码器计数增量与换算速度、电磁四通道与横偏/有效标志，左键返回，采样由 TIM6 提供、约 100 ms 刷新显示）；选“开始运行”退出并调用 `ctrl_release_stop()` 解除停车、切回自检页；键值映射按 `key.c` 的 0 上、1 下、2 左、3 右
- 时基：HAL 用 SysTick；控制周期用 TIM6 中断
- 主循环：`app_main` 用 `HAL_GetTick` 时间片调度（按键扫描 10 ms、屏幕刷新 20 Hz、串口命令解析与 VOFA 波形 100 Hz，不加阻塞延时）；停车锁存且屏幕可用时先阻塞进入 `screen_menu()`（退出解除停车后恢复时间片）；实时任务全在 TIM6 回调
- 中断回调统一在用户模块实现（`HAL_TIM_PeriodElapsedCallback` 等），`stm32h7xx_it.c` 保持生成状态

## 六、编码与工程陷阱（H7 专属）

1. **DMA 不能访问 DTCM**（0x20000000 区域）：ADC/串口 DMA 缓冲必须放 AXI SRAM（0x24000000）或 D2 域 SRAM，不能用栈上数组。
2. **D-Cache 一致性**：D-Cache 已启用，DMA 读写缓冲需做 cache 维护（`SCB_CleanInvalidateDCache_by_Addr`）或用 MPU 配 non-cacheable 区域。
3. **ADC 时钟与采样档位**：16 位模式内核时钟 ≤50 MHz（当前 PLL2P 40 MHz）；H7 采样档位只有 1.5/2.5/8.5/16.5/32.5/64.5/387.5/810.5，**无 47.5 档位**，当前四路均 64.5 cycles。
4. **SPI123 内核时钟 ≤200 MHz（VOS0）**：不能把 PLL1Q（480 MHz）作 SPI123 时钟源（CubeMX 时钟树红色）；当前 PLL3P 60 MHz（PLL3 M=5/N=48/P=4），SPI2 /8=7.5 MHz、SPI3 /2=30 MHz。
5. **CubeMX 时钟自动求解会改坏时钟**：弹窗 "automatic clock issues solver" / "Resolve Clock Issues" 会重算全部 PLL 的 M/N/P 参数，可能破坏当前 480 MHz 配置；出现红色一律手动修正并选 No。
6. **TIM1/TIM8 的 PWM 输出受 MOE 门控**：HAL 的 `HAL_TIM_PWM_Start` 会自动置位；若改互补/刹车配置需显式核对。
7. **TIM1 CCR 预装载**：H7 HAL 的 `TIM_OC_InitTypeDef` 无 OCPreload 字段、CubeMX 无该选项，代码用 `__HAL_TIM_ENABLE_OCxPRELOAD`。
8. **CubeMX 重新生成会重置 Keil 工程选项**（MicroLIB、调试器、优化等级），每次生成后检查；自定义 scatter `four-wheel-drive_electromagnetic_car.sct`（IROM 0x1C000、`.ramfunc` 放 AXI SRAM）也需核对未被改回。
9. **128 KB Flash 预算**：当前工程 Code=70008 B / RO=1516 B（≈69.8 KB，55%）；IROM1/自定义 scatter 限 `0x08000000` 起 `0x1C000`（112 KB），末尾 16 KB（`0x0801C000–0x0801FFFF`）留作参数追加日志（512 槽 × 32 B，运行期不链接不擦除；重新下载固件会擦除整扇区）；`.ramfunc` 放 AXI SRAM；-Os、MicroLIB、避免浮点 printf；大块数据放外部 QSPI。
10. **C 规范**：C99、`stdint.h` 固定宽度类型、禁止 `malloc`、命名小写下划线（详细规则见 `~/.claude/rules/c-embedded.md`，读写 .c/.h 时自动注入）。
11. **git**：本地仓库，无远程；提交信息 `<类型>: <中文描述>`，不写 AI 署名。
12. **TIM6 中断内不能依赖 HAL 的 SysTick 超时**：TIM6 抢占优先级 0 高于 SysTick 15，`HAL_GetTick()` 在 TIM6 中断内不会推进；不得在 TIM6 中断调用依赖 `HAL_GetTick` 超时的 HAL 阻塞接口。ADC 已改有界自旋等 EOC/EOS；`imu963ra.c` 的 SPI2 读写也已改为固定自旋上限的有界轮询（`IMU963RA_SPI_SPIN_LIMIT`，正常 13 字节 @7.5 MHz 约 15 µs，异常到上限返回 false），不再调用 HAL SPI 阻塞接口，可在 TIM6 控制中断中调用。

## 七、待确认项

1. 编码器已确认轮趣 MG513P30 霍尔版 13 ppr（TI12 四倍频 × 1:30 = 1560 计数/车轮转，5 ms 满速约 48 计数，驱动输出原始计数增量）；到货手动转一圈核对计数
2. 电池形态与容量（3S 锂电 / 12V 电源）
3. 电磁线圈来源（自绕 / 成品电感）
4. 屏 INT 不接的通信可靠性（到货实测；必要时飞线 PB4 或改板）
5. 装车后标定项（所有模块物理位置/朝向：电机与编码器↔车轮位置及正方向、线圈通道↔位置及极性、IMU 安装轴与角速度符号）

## 参考

- 总体方案：`docs/二级项目整体方案规划.md`
- 数据手册：STM32H750xB DS12556 Rev 8（引脚复用、ADC 通道、电气特性）
- HAL 固件：STM32CubeH7 V1.13.1（`Drivers/STM32H7xx_HAL_Driver`）
- 课程参考实现：`龙哥开源/测控二级项目/报告/测控二级项目.pdf`（G431 + EG2132 + HAL）
- 逐飞驱动移植参考（只读，GBK 编码，勿直接复制文件）：`D:\project\NXP\RT1064_Library-master\SeekFree_RT1064_Opensource_Library\libraries\zf_device\` 的 `zf_device_imu963ra.[ch]` 与 `zf_device_ips200pro.[ch]`
