# 电磁循迹四驱小车

本项目是测控二级项目（传感器与单片机应用综合实践）的电磁循迹四驱小车固件工程：STM32H750VBT6 核心板 + TB6612 四路驱动 + 4 路电磁线圈循迹，目标是在 PVC 赛道（含圆环、坡道、直角弯）上全自主行驶。

当前状态：CubeMX 外设配置已完成；`code/` 模块已挂入 Keil 工程，`app_init` / `app_main` 已接入 `main.c`，TIM6 5 ms 节拍调度（`isr.c`）与主循环时间片调度（按键 10 ms / 串口调试 100 Hz）（2026-12-19 构建 0 Error / 0 Warning，Code=73884 B ≈ 72.2 KB）；按键扫描、IPS200PRO 协议屏驱动与启动页、主循环参数菜单（屏幕必需，初始化失败进 Error_Handler；上电必停菜单、串口 stop 直接停车回到菜单、选开始运行关屏延时约 1 s 后恢复运行；速度统一整数脉冲/5 ms，菜单显示脉冲设置值及对应真实速度；转向 KP/KP2/KD/KD2 + 传感器数据只读页，内部 Flash 追加日志保存）、USART1 调试串口（中断 + 环形缓冲）与 VOFA+ JustFloat 波形发送（8 通道 @100 Hz，仅发车后发送，接收文本行 `stop` 停车命令）、IMU963RA 六轴驱动（不移植磁力计；陀螺零偏为 `imu963ra.c` 手填常量）、四路编码器计数驱动（霍尔 13 ppr，原始计数增量，方向表在 `encoder.c`）、电磁四通道采样与横偏解算、TB6612 四路电机驱动（方向表在 `motor.c`）、`ctrl` 控制层（四轮速度增量式 PID、双PD 转向、直道/直角弯元素状态机、电磁失效降速、逐轮堵转降额、基础速度三档整数步进缓启动）已实现；当前默认速度/转向增益/转向差速限幅为 0，装车标定与实车整定待做；正式仪表盘与运行期按键消费待实现；主板已开板（引脚固定），待硬件到货后按 `docs/软件配置方案.md` 第 6 节逐项实测。

## 文档索引

| 文档 | 内容 |
| --- | --- |
| `docs/二级项目整体方案规划.md` | 总体方案：选型、电气预算、引脚权威定义、控制策略、实施计划 |
| `docs/电磁检测方案.md` | 电磁检测与线圈：原理、线圈制作与谐振、系统扫描验收 |
| `docs/调理板设计方案.md` | 调理板画板规范：电路链路与参数、BOM、电源、接口、调试验收 |
| `docs/主板设计方案.md` | 主板画板规范：引脚总表、电源树、模块接口、评审清单 |
| `docs/软件配置方案.md` | 逐外设配置参数、生成验证步骤、实测方法 |
| `docs/任务书缺口清单.md` | 任务书与实施方案的要求缺口及补齐方向 |
| `CLAUDE.md` | AI 协作速查（引脚、HAL 接口、工程陷阱） |

## 目录结构

```text
CLAUDE.md / README.md                      # 工程入口与速查
task_plan.md / findings.md / progress.md   # 跨会话任务计划、调研结论、阶段进度
docs/                                      # 项目文档
├── 二级项目整体方案规划.md                 # 总体方案（权威文档）
├── 电磁检测方案.md                         # 电磁检测与线圈
├── 调理板设计方案.md                       # 电磁调理板电路与接口
├── 主板设计方案.md                         # 主板画板规范
├── 软件配置方案.md                         # CubeMX 逐外设配置与实测方法
├── 任务书缺口清单.md                       # 任务书/实施方案缺口与补齐方向
└── 图片/                                   # 模块接口截图（TB6612 / IPS200PRO / IMU963RA）
four-wheel-drive_electromagnetic_car/      # CubeMX 工程（Core 生成代码 / code 用户模块 / Drivers / MDK-ARM）
龙哥开源/                                  # 课程参考实现（gitignore，不入库）
```

## 快速开始

1. 安装 Keil MDK 5.33+，并安装 STM32H7xx_DFP 设备包；
2. 打开 `four-wheel-drive_electromagnetic_car/MDK-ARM/four-wheel-drive_electromagnetic_car.uvprojx`；
3. Build 编译，输出 `MDK-ARM/four-wheel-drive_electromagnetic_car/four-wheel-drive_electromagnetic_car.hex`；
4. 烧录：XTARK 无线 DAP 直插核心板板载 8 针烧录口（SWD + 串口透传）。

修改外设时用 STM32CubeMX 6.17 打开 `.ioc`，GENERATE CODE 后回 Keil 复查 MicroLIB、调试器与优化等级（会被重置）。

## 注意事项

- 引脚分配以 `docs/二级项目整体方案规划.md` 3.3 节为准；
- 编码器必须 3.3 V 供电（PA7 仅 3.3 V 耐受）；
- 屏 INT 不接、PB4 未分配；驱动已跳过 INT 等待，到货实测确认（见 `docs/软件配置方案.md` 第 8 节）；蜂鸣器本版不配置（PE8 预留）；
- 调试串口 USART1（115200 8N1，经无线 DAP 虚拟串口）：PC 端 VOFA+ 选 JustFloat 引擎、8 通道、Δt=10 ms；VOFA 波形只在菜单选“开始运行”发车后发送，菜单期间不发送；发送文本行 `stop` 直接停车进入参数菜单并停止波形，选“开始运行”返回后恢复；串口发送方向只有 JustFloat 帧（不回显文本，不混日志）；调参走屏幕菜单；退出菜单恢复运行前清空串口 RX 环与行解析残留，菜单/停机期间积压的 `stop` 不会误触发；
- 参数菜单中的 6 个参数（直道/弯道速度（uint16 整数脉冲/5 ms）、转向 KP/KP2/KD/KD2）可保存到内部 Flash 末尾 16 KB 追加日志（512 槽 × 32 B，version=3），正常运行掉电保持；重新下载固件会擦除整个 128 KB Sector 0（含参数日志），调参后重新烧录需重新保存；速度页显示整数脉冲设置值（步长 1 脉冲，直道 0–47、弯道 0–38 脉冲/5 ms）及对应真实速度；
- 装车方向/左右标定：编码器计数方向在 `encoder.c` 的 `s_encoder_dir[4]`、电机驱动方向在 `motor.c` 的 `s_motor_dir[4]`（±1 手动改，驱动内生效）；控制层 `ctrl.c` 只保留左右归属 `s_wheel_side[4]`；当前 `g_app_params` 默认速度与转向增益/差速限幅为 0，装车标定与实车整定前小车不会运动，速度环参数需在 `app_params.c` 修改默认值；
- 屏幕为发车必需外设（初始化失败进 Error_Handler）；运行态关闭背光且不刷新屏幕，回到菜单时重新点亮；选“开始运行”后关屏并延时约 1 s 再放行控制，基础目标从 0 按整数分频步进缓启动（起步 3/20、运行加速 6/20、减速 15/20 脉冲/拍，即约 0.15/0.30/0.75 脉冲/5 ms）；进入菜单时已按住的键须松开重按才响应；陀螺零偏由手动测量后填入 `imu963ra.c` 的 `IMU963RA_GYRO_BIAS_X/Y/Z_DPS` 常量（默认 0），电磁不需要零偏常量；
- 硬件到货后按 `docs/软件配置方案.md` 第 6 节逐项实测；改 CubeMX 配置后重新生成并在 Keil 复查工程选项与编译结果。
- VS Code + clangd：工程根已生成 `.clangd` 与 `compile_flags.txt`（由 `.uvprojx` 生成，含 `code` 路径）；改宏或 include 路径后重跑 `keil-clangd-setup`，诊断未刷新时执行 `clangd: Restart language server`。
