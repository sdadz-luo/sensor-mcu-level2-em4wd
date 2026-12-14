# CLAUDE.md

本项目是测控二级项目（传感器与单片机应用综合实践）的电磁循迹四驱小车固件工程。本文件面向 AI 协作者：动手前先读这里，再按需读 `方案规划.md`。

## 一、项目速览

| 项       | 值                                                                      |
| -------- | ----------------------------------------------------------------------- |
| 目标     | 四驱电磁循迹小车，跑 PVC 赛道（含圆环、坡道、直角弯）                   |
| 主控     | NXP RT1064DVL6A（Cortex-M7 @ 600 MHz，逐飞核心板）                      |
| 库       | 逐飞开源库 **V3.11.0** + NXP SDK 2.12（`RT1064/libraries`，**勿修改**） |
| 驱动     | TB6612 四路版（2 片 TB6612FNG，每路 1.2A 连续 / 3.2A 峰值）             |
| 电机     | WHEELTEC MG513 12V 4W 1:30 + GMR 500 ppr 编码器 ×4，85mm 轮             |
| 速度基线 | 空载 366 rpm ≈ 1.63 m/s；额定 293 rpm ≈ 1.30 m/s；车重目标 ≤ 1.5 kg     |
| 当前状态 | 规划阶段（v0.2），代码未开始，工程为逐飞裸模板                          |

**单一事实源**：硬件选型、电气预算、控制策略、实施计划以 `方案规划.md` 为准；电磁检测硬件（线圈、调理电路、接口约定、调试验收）以 `电磁检测方案.md` 为准。本文件只放 AI 协作必需的速查信息，不重复细节。

## 二、目录结构

```text
方案规划.md                 # 总体方案（权威文档）
电磁检测方案.md             # 电磁专项（面向硬件）：线圈/调理电路/接口/调试
RT1064/                    # 开发工程
├── libraries/             # 逐飞库 V3.11.0 + SDK（勿改）
└── project/
    ├── code/              # 用户代码，平铺放这里（参考工程习惯）
    ├── user/src|inc/      # main.c / isr.c（注意：GBK 编码）
    └── mdk/               # Keil 工程 rt1064.uvprojx
龙哥开源/                   # 课程参考实现（G431 方案），已 gitignore，不入库
```

外部参考工程（不在本仓库）：`D:\project\NXP\ysu-znc-21-smarteyes` —— 燕大智能车国二工程，RT1064 + 逐飞库 V3.9.2，四轮底盘，引脚分配与编码器/电机实现可直接参考。

## 三、构建与烧录

| 项       | 值                                                                        |
| -------- | ------------------------------------------------------------------------- |
| IDE      | Keil MDK 5.33+，工程 `RT1064/project/mdk/rt1064.uvprojx`                  |
| 目标     | `nor_sdram_zf_dtcm`                                                       |
| 输出     | `rt1064`（hex/axf）                                                       |
| 烧录     | DAP-Link / J-Link；下载算法配置在 `mdk/ini/evkmimxrt1064_flexspi_nor.ini` |
| 新增文件 | 放入 `project/code/`，**并在 Keil 工程树中手动添加**，否则不参与编译      |

无命令行构建方式。

## 四、引脚分配（改代码前必读）

权威定义见 `方案规划.md` 3.3 节，此处为速查：

| 功能                                  | 引脚                                |
| ------------------------------------- | ----------------------------------- |
| 编码器 FL/FR/BL/BR（QTIMER 正交解码） | C0/C1、C2/C24、C3/C25、B18/B19      |
| 电机 PWM ×4（eFlexPWM，17 kHz）       | D12、D14、D0、D2                    |
| 电机方向 ×8（AIN1/AIN2）              | D13/D4、D15/D5、D1/D6、D3/D7        |
| 电磁 ADC ×4                           | B14、B15、B16、B17                  |
| IMU（SPI）                            | C23(CK)/C22(MOSI)/C21(MISO)/C20(CS) |
| 调试串口 LPUART1                      | B12(TX)/B13(RX)                     |
| 无线串口 LPUART8                      | D16(TX)/D17(RX)                     |

- TB6612 接法：每电机 1 路 PWM（PWMA 调速）+ 2 路 GPIO（AIN1/AIN2 定方向）；STBY 拉高
- 编码器供电 3.3V（编码器输出上拉随 VCC，直连 MCU IO 无需电平转换）
- B18/B19 被编码器占用后，ADC 只剩 B14–B17 四路，扩展时不可再动

## 五、逐飞库关键 API（V3.11.0）

函数签名以 `RT1064/libraries/zf_driver/*.h` 为准，常用入口：

- 编码器：`encoder_quad_init(ENCODER, A_PIN, B_PIN)`；`encoder_get_count(ENCODER)` —— **增量读取、读后清零**，无需处理 16 位回绕
- PWM：`pwm_init(PWMx_MODULEx_CHx_Dxx, freq, duty)`；`pwm_set_duty(pin, duty)` —— duty 范围 0–10000
- GPIO：`gpio_init(...)`、`gpio_set_level(...)`
- ADC：`adc_init(...)`、`adc_convert(...)`
- 串口：`uart_init(UART_n, baud, rx_pin, tx_pin)`、`uart_write_buffer`
- 调试：`debug_init()` + `printf` 重定向
- IMU：`icm20602_init()` 或 `imu963ra_init()`（按实物选）

引脚宏风格：`PWM1_MODULE0_CHA_D12`、`QTIMER1_ENCODER1_CH1_C0` 这类库枚举，**禁止写裸寄存器地址**。

## 六、编码与工程陷阱

1. **GBK 编码文件**：`project/user/src/main.c`、`isr.c`、逐飞库源文件、`libraries/doc/version.txt` 均为 GBK。Edit/Write 工具拒绝非 UTF-8 文件——修改时先用 PowerShell 转码或新建 UTF-8 文件再处理，不要强行覆盖原文件。
2. **库版本差异**：本工程 V3.11.0，参考工程 V3.9.2。API 兼容，但新增设备（IMU660RC 等）与文件行号不同，抄代码时以本库头文件为准。
3. **控制周期**：规划为 1 kHz 速度环（参考工程用 PIT 5 ms 中断 + 5 ms 周期），中断路由集中在 `user/src/isr.c`。
4. **C 规范**：C99、`stdint.h` 固定宽度类型、禁止 `malloc`、命名小写下划线（详细规则见全局 CLAUDE.md 的 C 嵌入式规范）。
5. **git**：本地仓库，无远程；提交信息 `<类型>: <中文描述>`，不写 AI 署名。

## 七、待确认项（妨碍开工）

1. 课程是否限定主控芯片（RT1064 vs 回退 G431，见 `方案规划.md` 3.4）
2. 编码器版本（GMR 500 ppr 推荐 / 霍尔 13 ppr）
3. IMU 具体型号（ICM20602 / IMU963RA / ICM42688）
4. 电池形态与容量（3S 锂电 / 12V 电源）
5. 电磁线圈来源（自绕 / 成品电感）

## 参考

- 总体方案：`方案规划.md`
- 参考工程：`D:\project\NXP\ysu-znc-21-smarteyes`（引脚表见其 `CLAUDE.md` 第十一节）
- 逐飞库文档：`RT1064/libraries/doc`；推荐引脚：`RT1064/project/RT1064智能车推荐引脚分配.txt`
- 课程参考实现：`龙哥开源/测控二级项目/报告/测控二级项目.pdf`（G431 + EG2132 方案）
