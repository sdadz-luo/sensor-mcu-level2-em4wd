# CLAUDE.md

本项目是测控二级项目（传感器与单片机应用综合实践）的电磁循迹四驱小车固件工程。本文件面向 AI 协作者：动手前先读这里，再按需读 `方案规划.md`。

## 一、项目速览

| 项       | 值                                                                     |
| -------- | ---------------------------------------------------------------------- |
| 目标     | 四驱电磁循迹小车，跑 PVC 赛道（含圆环、坡道、直角弯）                   |
| 主控     | STM32H750VBT6 核心板（鹿小班 LXB750VB-P1，480 MHz，128 KB Flash / 1 MB RAM）  |
| 库       | STM32CubeH7 HAL V1.13.1，CubeMX 6.17 生成工程                           |
| 驱动     | TB6612 四路版（2 片 TB6612FNG，每路 1.2A 连续 / 3.2A 峰值）             |
| 电机     | WHEELTEC MG513 12V 4W 1:30 + GMR 500 ppr 编码器 ×4，85mm 轮             |
| 外设     | IMU963RA（SPI2）、逐飞 IPS200PRO 2.0 寸协议屏（SPI3）、五向按键、USART1 调试串口 |
| 速度基线 | 空载 366 rpm ≈ 1.63 m/s；额定 293 rpm ≈ 1.30 m/s；车重目标 ≤ 1.5 kg     |
| 当前状态 | 工程骨架已建（480 MHz + Cache + SWD + 4 KB 栈），外设待配置             |

**单一事实源**：硬件选型、电气预算、控制策略、实施计划以 `方案规划.md` 为准；电磁检测硬件（线圈、调理电路、接口约定、调试验收）以 `电磁检测方案.md` 为准。本文件只放 AI 协作必需的速查信息，不重复细节。

## 二、目录结构

```text
方案规划.md                 # 总体方案（权威文档）
电磁检测方案.md             # 电磁专项（面向硬件）：线圈/调理电路/接口/调试
底板设计方案.md             # 底板画板规范：引脚总表/电源树/模块接口/评审清单
CubeMX配置方案.md           # CubeMX 逐外设配置参数与检查结果
图片/                       # 模块接口截图（TB6612 / IPS200PRO / IMU963RA）
four-wheel-drive_electromagnetic_car/   # CubeMX 工程
├── four-wheel-drive_electromagnetic_car.ioc   # CubeMX 配置（引脚/时钟/外设）
├── Core/Src|Inc/           # 生成代码 + 用户模块（bsp_*.c、ctrl_*.c）
├── Drivers/                # HAL 库（勿改）
└── MDK-ARM/                # Keil 工程 four-wheel-drive_electromagnetic_car.uvprojx
龙哥开源/                   # 课程参考实现（G431 + HAL），已 gitignore，不入库
```

## 三、构建与烧录

| 项       | 值                                                                                |
| -------- | --------------------------------------------------------------------------------- |
| 配置     | STM32CubeMX 6.17 打开 `.ioc`，改动后 GENERATE CODE                                 |
| IDE      | Keil MDK 5.33+，工程 `MDK-ARM/four-wheel-drive_electromagnetic_car.uvprojx`        |
| 输出     | `MDK-ARM/four-wheel-drive_electromagnetic_car/four-wheel-drive_electromagnetic_car.hex` |
| 烧录     | DAP-Link（SWD），Keil 下载算法用 STM32H7xx_DFP 自带                                 |
| 新增文件 | 放 `Core/Src`、`Core/Inc`，**并在 Keil 工程树中手动添加**，否则不参与编译           |

**CubeMX 重新生成后必查 Keil 工程选项**：MicroLIB、调试器（DAP-Link）、下载算法、优化等级会被重置为默认，需重新设置并 Ctrl+S 保存工程。

## 四、引脚分配（改代码前必读）

权威定义见 `方案规划.md` 3.3 节（已按 DS12556 数据手册核对），此处为速查：

| 功能 | 引脚 |
| --- | --- |
| 编码器 FL（TIM5） | PA0/PA1 |
| 编码器 FR（TIM3） | PA6/PA7 |
| 编码器 BL（TIM4） | PD12/PD13 |
| 编码器 BR（TIM8） | PC6/PC7 |
| 电机 PWM ×4（TIM1，17 kHz） | PE9/PE11/PE13/PE14 |
| 电机方向 ×8 | PD3–PD10 |
| 电磁 ADC ×4（ADC1） | PA2/PA3/PA4/PA5（INP14/15/18/19） |
| IMU（SPI2，IMU963RA） | PB12(CS)/PB13(SCK)/PB14(MISO)/PB15(MOSI) |
| 调试串口 USART1（唯一，走核心板烧录口） | PA9(TX)/PA10(RX) |
| STBY | PD11（两片 TB6612 并联） |
| 五向按键 | PE2–PE5（上/下/左/右，输入上拉） |
| IPS200PRO 屏（SPI3 只发送，30 MHz） | PB3(SCK)/PB5(MOSI)/PE10(CS)/PE12(RST)/PB4(INT 输入上拉) |
| 1 kHz 时基 | TIM6（内部） |

- 核心板：鹿小班 LXB750VB-P1，板载 8 针烧录口（5V/GND/DIO/CLK/3V3/RST/TXD/RXD），XTARK 无线 DAP 直插；底板不引烧录/串口
- TB6612 接法：每电机 1 路 PWM + 2 路 GPIO（AIN1/AIN2）；STBY 并联到 PD11 拉高
- 编码器 3.3V 供电，直连 MCU IO；输入建议开内部上拉（PA7 仅 3.3V 耐受，必须 3.3V 供电）
- PA13/PA14 走核心板 SWD 烧录口，不可占用；PA9/PA10 被烧录口串口占用，底板不可他用

## 五、HAL 关键接口与工程约定

- 编码器：`HAL_TIM_Encoder_Start(&htim, TIM_CHANNEL_ALL)`；`__HAL_TIM_GET_COUNTER(&htim)` 读计数
- PWM：`HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_x)`；`__HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_x, ccr)`
- ADC：`HAL_ADC_Start_DMA` / `HAL_ADC_Start`；上电先 `HAL_ADCEx_Calibration_Start`
- 串口：`HAL_UART_Transmit` / `HAL_UART_Receive_IT` / DMA
- 时基：HAL 用 SysTick；控制周期用 TIM6 中断
- 中断回调统一在用户模块实现（`HAL_TIM_PeriodElapsedCallback` 等），`stm32h7xx_it.c` 保持生成状态

## 六、编码与工程陷阱（H7 专属）

1. **DMA 不能访问 DTCM**（0x20000000 区域）：ADC/串口 DMA 缓冲必须放 AXI SRAM（0x24000000）或 D2 域 SRAM，不能用栈上数组。
2. **D-Cache 一致性**：D-Cache 已启用，DMA 读写缓冲需做 cache 维护（`SCB_CleanInvalidateDCache_by_Addr`）或用 MPU 配 non-cacheable 区域。
3. **ADC 时钟上限**：16 位模式 ADC 内核时钟 ≤50 MHz，配 ADC 时在 CubeMX 时钟树把 PLL2P 分频到 ≤50 MHz。
4. **TIM1/TIM8 的 PWM 输出受 MOE 门控**：HAL 的 `HAL_TIM_PWM_Start` 会置位；若改互补/刹车配置需显式核对。
5. **CubeMX 重新生成会重置 Keil 工程选项**（MicroLIB、调试器、优化等级），每次生成后检查。
6. **128 KB Flash 预算**：-Os、MicroLIB、避免 newlib 浮点 printf；大块数据放外部 QSPI。
7. **C 规范**：C99、`stdint.h` 固定宽度类型、禁止 `malloc`、命名小写下划线（详细规则见全局 CLAUDE.md 的 C 嵌入式规范）。
8. **git**：本地仓库，无远程；提交信息 `<类型>: <中文描述>`，不写 AI 署名。

## 七、待确认项

1. 编码器版本（GMR 500 ppr 推荐 / 霍尔 13 ppr）
2. IMU 具体型号（ICM20602 / IMU963RA / ICM42688）
3. 电池形态与容量（3S 锂电 / 12V 电源）
4. 电磁线圈来源（自绕 / 成品电感）

## 参考

- 总体方案：`方案规划.md`
- 数据手册：STM32H750xB DS12556 Rev 8（引脚复用、ADC 通道、电气特性）
- HAL 固件：STM32CubeH7 V1.13.1（`Drivers/STM32H7xx_HAL_Driver`）
- 课程参考实现：`龙哥开源/测控二级项目/报告/测控二级项目.pdf`（G431 + EG2132 + HAL）
- 逐飞驱动移植参考（只读，GBK 编码，勿直接复制文件）：`D:\project\NXP\RT1064_Library-master\SeekFree_RT1064_Opensource_Library\libraries\zf_device\` 的 `zf_device_imu963ra.[ch]` 与 `zf_device_ips200pro.[ch]`
