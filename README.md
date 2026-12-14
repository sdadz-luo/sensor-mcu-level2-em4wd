# 电磁循迹四驱小车

本项目是测控二级项目（传感器与单片机应用综合实践）的电磁循迹四驱小车固件工程：STM32H750VBT6 核心板 + TB6612 四路驱动 + 4 路电磁线圈循迹，目标是在 PVC 赛道（含圆环、坡道、直角弯）上全自主行驶。

当前状态：底板尚未制造（预计 2026 年 12 月下旬），软件处于工程配置阶段——CubeMX 外设已配置、生成代码可编译；参数修正项与硬件实测计划见 `CubeMX配置方案.md` 第 9 节。

## 文档索引

| 文档 | 内容 |
| --- | --- |
| `方案规划.md` | 总体方案：选型、电气预算、引脚权威定义、控制策略、实施计划 |
| `电磁检测方案.md` | 电磁传感硬件：线圈、谐振、调理电路、接口与验收 |
| `底板设计方案.md` | 底板画板规范：引脚总表、电源树、模块接口、评审清单 |
| `CubeMX配置方案.md` | 逐外设配置参数、首次配置检查结果、实测方法 |
| `CLAUDE.md` | AI 协作速查（引脚、HAL 接口、工程陷阱） |

## 目录结构

```text
方案规划.md / 电磁检测方案.md / 底板设计方案.md / CubeMX配置方案.md
图片/                                  模块接口截图（TB6612 / IPS200PRO / IMU963RA）
four-wheel-drive_electromagnetic_car/  CubeMX 工程（Core / Drivers / MDK-ARM）
龙哥开源/                              课程参考实现（gitignore，不入库）
```

## 快速开始

1. 安装 Keil MDK 5.33+，并安装 STM32H7xx_DFP 设备包；
2. 打开 `four-wheel-drive_electromagnetic_car/MDK-ARM/four-wheel-drive_electromagnetic_car.uvprojx`；
3. Build 编译，输出 `MDK-ARM/four-wheel-drive_electromagnetic_car/four-wheel-drive_electromagnetic_car.hex`；
4. 烧录：XTARK 无线 DAP 直插核心板板载 8 针烧录口（SWD + 串口透传）。

修改外设时用 STM32CubeMX 6.17 打开 `.ioc`，GENERATE CODE 后回 Keil 复查 MicroLIB、调试器与优化等级（会被重置）。

## 注意事项

- 引脚分配以 `方案规划.md` 3.3 节为准；
- 编码器必须 3.3 V 供电（PA7 仅 3.3 V 耐受）；
- 屏 INT 不可悬空（PB4 输入上拉，屏通讯就绪信号）；
- 硬件到货前先完成 `CubeMX配置方案.md` 9.2 的参数修正并重新生成代码。
