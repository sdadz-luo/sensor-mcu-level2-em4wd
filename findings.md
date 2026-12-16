# 调研结论（findings）

> 过程与外部结论只记于此，每条标注来源；项目文档只写最终结论。

## 硬件与 CubeMX 约束

- **SPI123 内核时钟上限**：CubeMX 6.17 H7 设备库 `SPI123Freq_Value` Max：VOS0 200 MHz、VOS2 150 MHz、VOS3 100 MHz。SPI Prescaler 只分频最终 SCK，不改变内核时钟合法性；PLL1Q（480 MHz）不能作 SPI123 时钟源。来源：`D:\cubeMX\db\mcu\IP\RCC-STM32H7_rcc_v1_0_Modes.xml`（2026-12-16 读取）。
- **SPI 时钟可行方案**：PLL3P 60 MHz（PLL3 M=5/N=48/P=4，HSE 25 MHz → VCO 240 MHz）→ SPI2 /8 = 7.5 MHz（LSM6DSO 上限 10 MHz）、SPI3 /2 = 30 MHz（IPS200PRO 参考上限 40 MHz）。来源：CubeMX 配置 + 方案文档。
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

## 文档口径

- 2026-12-16 用户要求：项目文档不留历史（不写检查过程、旧值、已解决条目、勘误叙述）；只写当前有效配置与结论。过程记录进 `progress.md` 与 git 历史。
- 项目布局：`task_plan.md` / `findings.md` / `progress.md` 放在项目根目录；项目文档与 `图片/` 放在 `docs/`。
- 文档改名（2026-12-16）：`方案规划.md` → `docs/二级项目整体方案规划.md`；`底板设计方案.md` → `docs/主板设计方案.md`；`CubeMX配置方案.md` → `docs/软件配置方案.md`；全文“底板”术语改为“主板”。
