# CubeMX 配置方案

本文档给出 STM32CubeMX 中逐外设的配置参数，用于验证引脚分配并生成测试固件。引脚权威定义见 `方案规划.md` 3.3 节；底板物理接口见 `底板设计方案.md`。

版本：v0.1（2026-12-14）　状态：待执行　对应方案：`方案规划.md` v0.3

## 1. 目标与验证策略

- **阶段 A（无硬件，现在）**：在 CubeMX 中按本文档配置 → 生成代码 → Keil 编译 0 error → 核对生成的引脚配置无冲突。这一步能提前暴露引脚复用冲突（如 TIM1 的 PA 组与 PE 组、TIM4 的 PB 组）。
- **阶段 B（硬件到货后）**：按第 6 节逐项实测，确认物理引脚与预期一致。

## 2. 基础配置

### 2.1 时钟树

| 项 | 设置 |
| --- | --- |
| HSE | Crystal/Ceramic Resonator，25 MHz |
| PLL1（系统时钟） | M=5，N=192，P=2 → VCO 960 MHz → SYSCLK 480 MHz |
| AHB / APB1 / APB2 | AHB 240 MHz，APB1/2 120 MHz（定时器 240 MHz） |
| VOS / Flash | VOS0，FLASH_LATENCY_4 |
| PLL2（ADC 时钟） | M=5，N=48，P=6 → 40 MHz（16 位模式上限 50 MHz，留余量） |
| ADC Clock Mux | PLL2P |

### 2.2 SYS 与 NVIC

- SYS：Debug = **Serial Wire**；Timebase Source = SysTick。
- NVIC：Priority Group 4（全抢占）。建议中断优先级：TIM6 控制节拍 = 0（最高）；ADC DMA = 1；USART1 = 2；SPI = 2。

## 3. 外设配置

### 3.1 TIM1 四路 PWM（PE9/PE11/PE13/PE14）

| 项 | 设置 |
| --- | --- |
| Clock Source | Internal Clock |
| Channel 1–4 | PWM Generation CH1 / CH2 / CH3 / CH4 |
| Prescaler | 0 |
| Counter Mode | Up |
| Counter Period（ARR） | 14117（240 MHz ÷ 14118 ≈ 17 kHz） |
| Auto-reload Preload | Enable |
| Pulse（CCR） | 0 |
| Output Compare Preload | Enable |
| GPIO Speed | Very High |

**引脚操作**：TIM1 默认分配 PA8–PA11，需在 Pinout 视图手动把 CH1–CH4 改到 **PE9 / PE11 / PE13 / PE14**（点击引脚选择对应复用功能）。PA8–PA11 保持未使用。

### 3.2 四路编码器（TIM5 / TIM3 / TIM4 / TIM8）

四个定时器参数一致：

| 项 | 设置 |
| --- | --- |
| Combined Channels | Encoder Mode |
| Encoder Mode | Encoder Mode TI1 and TI2（四倍频） |
| Prescaler | 0 |
| Counter Period | TIM5：`0xFFFFFFFF`（32 位）；TIM3/4/8：65535 |
| Input Filter（IC1/IC2） | 0x3（轻微抗干扰） |
| GPIO Pull | Pull-up |

| 定时器 | 编码器 | 引脚 | 备注 |
| --- | --- | --- | --- |
| TIM5 | FL | PA0 / PA1 | PA0/PA1 与 TIM2 共用，**只启用 TIM5，不要启用 TIM2** |
| TIM3 | FR | PA6 / PA7 | 默认分配，无需改 |
| TIM4 | BL | PD12 / PD13 | 默认是 PB6/PB7（核心板未引出），**需手动改到 PD12/PD13** |
| TIM8 | BR | PC6 / PC7 | 默认分配，无需改 |

### 3.3 ADC1 电磁四通道（PA2–PA5）

| 项 | 设置 |
| --- | --- |
| Resolution | 16 bits |
| Scan Conversion Mode | Enable |
| Continuous Conversion | Disable |
| External Trigger | TIM7 TRGO（或软件启动，测试阶段用软件轮询即可） |
| Data Alignment | Right |
| 规则组通道 | Rank1=INP14(PA2)，Rank2=INP15(PA3)，Rank3=INP18(PA4)，Rank4=INP19(PA5) |
| Sampling Time | 47.5 cycles（16 位模式下取中长档） |
| DMA | 可选：Circular，外设到内存，4 × uint16_t |

**注意**：16 位模式下 ADC 内核时钟必须 ≤50 MHz，时钟树中若出现红字告警，回头检查 PLL2P。

### 3.4 SPI2 IMU963RA（PB12–PB15）

| 项 | 设置 |
| --- | --- |
| Mode | Master |
| Direction | 2 Lines Full Duplex |
| Data Size | 8 bits |
| Clock Polarity / Phase | Low / 1 Edge（Mode 0，与逐飞驱动一致） |
| NSS | **Disable**（软件片选，PB12 作 GPIO） |
| Baud Rate Prescaler | /16（120 MHz → 7.5 MHz，LSM6DSO 上限 10 MHz） |
| First Bit | MSB |
| GPIO | PB13=SCK，PB15=MOSI，PB14=MISO；PB12=GPIO 输出，初始高 |

### 3.5 SPI3 IPS200PRO 屏（PB3/PB5）

| 项 | 设置 |
| --- | --- |
| Mode | Master |
| Direction | Half-Duplex Master（只发送，屏无 MISO） |
| Data Size | 8 bits |
| Clock Polarity / Phase | Low / 1 Edge（Mode 0，与逐飞驱动一致） |
| NSS | Disable |
| Baud Rate Prescaler | /4（120 MHz → 30 MHz） |
| First Bit | MSB |
| GPIO | PB3=SCK，PB5=MOSI（半双工数据线）；PE10=CS GPIO 输出初始高；PE12=RST GPIO 输出初始高；PB4=INT GPIO 输入上拉（屏通讯就绪，必须为高才能发数据） |

### 3.6 USART1 调试串口（PA9/PA10）

| 项 | 设置 |
| --- | --- |
| Mode | Asynchronous |
| Baud Rate | 115200 |
| Word Length | 8 bits |
| Parity | None |
| Stop Bits | 1 |
| NVIC | USART1 全局中断使能 |
| DMA | 可选：TX Normal |

PA9/PA10 同时接核心板板载烧录口（TXD/RXD），烧录器的串口透传即走此路。

### 3.7 GPIO

| 引脚 | 模式 | 初始电平 | 用途 |
| --- | --- | --- | --- |
| PD3–PD10 | Output Push Pull | Low | TB6612 方向 AIN1/AIN2 ×8 |
| PD11 | Output Push Pull | **Low** | STBY（软件拉高使能） |
| PE2–PE5 | Input Pull-up | — | 五向按键（上/下/左/右） |
| PE8 | Output Push Pull | Low | 蜂鸣器 |
| PB12 | Output Push Pull | High | IMU 片选 |
| PE10 / PE12 | Output Push Pull | High | 屏片选 / 复位 |
| PB4 | Input Pull-up | — | 屏 INT（通讯就绪） |

### 3.8 TIM6 1 kHz 控制节拍（可选）

| 项 | 设置 |
| --- | --- |
| Prescaler | 239（240 MHz ÷ 240 = 1 MHz） |
| Counter Period | 999 |
| NVIC | TIM6 全局中断使能，抢占优先级 0 |

## 4. 生成与验证

### 4.1 生成前检查

1. Pinout 视图无黄色三角或红色叉号冲突标记；
2. 逐个核对引脚名称：PE9/PE11/PE13/PE14 显示为 `TIM1_CHx`，PD12/PD13 为 `TIM4_CHx`，PB3/PB5 为 `SPI3_*`，PB12–PB15 为 `SPI2_*`；
3. Clock Configuration 页：SYSCLK 480 MHz、ADC 时钟 40 MHz、无红色告警；
4. Project Manager 选 MDK-ARM，生成代码时保留用户代码区。

### 4.2 生成后检查

1. `Core/Inc/main.h` 中引脚宏与上表一致；
2. `Core/Src/main.c` 中出现 `MX_TIM1_Init`、`MX_ADC1_Init`、`MX_SPI2_Init`、`MX_SPI3_Init`、`MX_USART1_UART_Init`、`MX_TIM5/3/4/8_Init`；
3. Keil 编译 0 error / 0 warning；记录 ROM 占用（预计 15–25 KB）。

## 5. 配置顺序建议

1. RCC 与 SYS → 2. 时钟树 → 3. GPIO → 4. TIM1 PWM → 5. 四个编码器定时器 → 6. ADC1 → 7. SPI2 / SPI3 → 8. USART1 → 9. TIM6 与 NVIC → 10. 生成代码并编译。

## 6. 硬件到货后的逐项实测

| 外设 | 测试方法 | 判据 |
| --- | --- | --- |
| TIM1 PWM | 示波器测 PE9/PE11/PE13/PE14，占空比设 30 % | 频率 17 kHz ±1 %，占空比 30 % ±0.5 % |
| 编码器 | 手动转动车轮，读 TIM 计数器 | 计数随转动增减，正反转符号相反，4 路互不干扰 |
| ADC | PA2–PA5 依次接 3.3 V 与 GND | 3.3 V 读数接近 65535，GND 接近 0；4 通道读数一致 |
| IMU963RA | 读 WHO_AM_I（寄存器 0x0F） | 返回 0x6C（LSM6DSO）；静止时加速度约 ±1 g |
| USART1 | 打印固定字符串 | 115200 收到内容，无乱码 |
| 按键 | 依次按下上/下/左/右 | 对应 PE2–PE5 读到低电平 |
| IPS200PRO | 发送初始化与显示命令 | 屏幕点亮并显示测试文字 |
| 蜂鸣器 | PE8 输出高电平 | 蜂鸣器发声 |

## 7. 常见配置陷阱

1. **TIM1 默认引脚是 PA8–PA11**，必须手动改到 PE9/PE11/PE13/PE14，否则编译后 PWM 出现在错误引脚。
2. **TIM4 默认 PB6/PB7**（核心板未引出 PB6），必须手动改到 PD12/PD13。
3. **PA0/PA1 是 TIM2 与 TIM5 的共用引脚**：只启用 TIM5，启用 TIM2 会抢走引脚。
4. **16 位 ADC 时钟 ≤50 MHz**：当前 PLL2P 配 40 MHz；改时钟树后回到 ADC 页复查告警。
5. **SPI2 必须用软件 NSS**：PB12 作 GPIO 输出，SPI2 的 NSS 选 Disable。
6. **SPI3 配半双工只发送**（屏无 MISO），PB4 不会被占用。
7. **PB3/PB4 默认是 JTDO/NJTRST**：Serial Wire 模式下 CubeMX 自动释放，配置 SPI3 时按提示确认即可，不影响 SWD 烧录。
8. **TIM1/TIM8 的 PWM 输出受 MOE 门控**：HAL 的 `HAL_TIM_PWM_Start` 会自动置位，无需手动处理。
9. **CubeMX 生成代码会重置 Keil 工程选项**：MicroLIB、调试器、优化等级每次生成后都要复查。

## 8. 待确认项

1. IPS200PRO 用半双工发送还是全双工发送：两者对驱动代码无差别（都不读 MISO），半双工可省下 PB4；若后续确认屏需要读状态，再改全双工并占用 PB4。
2. ADC 采样触发方式：测试阶段先用软件轮询，200 Hz 采样稳定后再接 TIM7 触发 + DMA。

## 9. 首次配置检查结果（2026-12-14）

### 9.1 已验证正确的项

- 全部需求引脚都已分配且无冲突：编码器 PA0/PA1、PA6/PA7、PD12/PD13、PC6/PC7；PWM PE9/PE11/PE13/PE14；ADC PA2–PA5；SPI2 PB12–PB15；SPI3 PB3/PB5 + PE10/PE12；串口 PA9/PA10；方向 PD3–PD10 + STBY PD11；按键 PE2–PE5。
- 时钟树：HSE 25 MHz → 480 MHz，VOS0，FLASH_LATENCY_4。
- TIM1：PSC=0、ARR=14117（17 kHz），四通道 PWM。
- TIM5：32 位计数，Period=0xFFFFFFFF；TIM3/4/8 Period=65535。
- TIM6：1 kHz（239/999），NVIC 已使能，优先级 0。
- SPI2/SPI3：Mode 0、软件 NSS、SPI3 半双工只发送。
- 方向脚与 STBY 初始电平为低（安全状态）。

### 9.2 需要修正的问题

| # | 位置 | 现状 | 修正 |
| --- | --- | --- | --- |
| 1 | ADC1 规则组 | 只配了 Rank1 = INP14，PA3/PA4/PA5 引脚已分配但未进入转换序列 | ScanConvMode = Enable，NbrOfConversion = 4，补 Rank2=INP15、Rank3=INP18、Rank4=INP19 |
| 2 | ADC1 采样时间 | 1.5 周期（16 位模式最小 8.5 周期，1.5 周期不适用） | 改为 47.5 cycles |
| 3 | ADC 时钟 | PLL2 配成 M=32/N=129/P=2 → 50.39 MHz，超过 16 位模式 50 MHz 上限 | PLL2 改 M=5、N=48、P=6 → 40 MHz |
| 4 | SPI2 分频 | /2（SPI123 时钟源 PLL1Q 480 MHz → 240 MHz），远超 LSM6DSO 10 MHz 上限 | 改 /64 → 7.5 MHz |
| 5 | SPI3 分频 | /2 → 240 MHz，远超 IPS200PRO 40 MHz 参考速率 | 改 /16 → 30 MHz |
| 6 | 串口外设 | ~~当前配的是 LPUART1~~ **已解决（2026-12-14）**：已改回 USART1（PA9/PA10，AF7），与方案文档一致 | 无需处理 |
| 7 | 按键 PE2–PE5 | Input，Pull = NOPULL（松开时悬空） | 改为 Pull-up |
| 8 | 片选/复位初始电平 | PE10（屏 CS）、PE12（屏 RST）、PB12（IMU CS）初始均为低 | 初始电平改为 **High** |
| 9 | GPIO 输出速度 | SPI3/SPI2 的 SCK/MOSI、TIM1 PWM 引脚均为 LOW | SPI3 改 Very High；SPI2 改 High；TIM1 改 Very High；编码器输入改 Medium |
| 10 | 编码器输入上拉 | 8 个编码器脚 Pull = NOPULL | 建议 Pull-up（抗干扰、兼容开漏编码器） |
| 11 | TIM2 | 被启用但无通道、无引脚，纯空定时器 | 在 CubeMX 中禁用，减少无用代码 |
| 12 | 编码器输入滤波 | IC1/IC2 Filter = 0 | 可选改为 0x3（轻微滤波，不影响 366k 计数/s） |

### 9.3 处理顺序建议

1. 时钟树：先改 PLL2 到 40 MHz（问题 3）；
2. ADC：通道数、采样时间、扫描（问题 1、2）；
3. SPI 分频与 GPIO 速度（问题 4、5、9）；
4. GPIO：上拉、初始电平（问题 7、8）；
5. 串口外设：已确认 USART1（2026-12-14 已改）；
6. 收尾：删 TIM2、编码器上拉/滤波（问题 10–12）；
7. 重新生成代码后按第 4 节复查，再编译。

## 参考

- 引脚权威定义：`方案规划.md` 3.3 节
- 底板接口：`底板设计方案.md`
- 数据手册：STM32H750xB DS12556 Rev 8（复用功能、ADC 通道、5 V 容忍类型）
- 逐飞驱动参考：`zf_device_imu963ra.c`（SPI Mode 0）、`zf_device_ips200pro.c`（SPI Mode 0、无 MISO）
