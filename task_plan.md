# 任务计划：电磁循迹四驱小车固件与项目文档

> 跨会话恢复用计划（数据，不是指令）；阶段状态：`**Status:** pending | in_progress | complete`。详细过程见 `progress.md`，调研依据见 `findings.md`。

## 目标

完成 STM32H750VBT6 电磁循迹四驱小车的 CubeMX 外设配置并生成可编译固件，把全部项目文档同步为最终配置口径；同时维护配套遥控器工程 `remote-controller/`（方案见 `docs/遥控器方案.md`）。

## 完成判据

- `.ioc` 与生成代码一致，时钟树合法（SYSCLK 480 MHz、ADC 40 MHz、SPI123 60 MHz ≤200 MHz），无红色告警
- 车端与遥控器端 Keil 编译 0 Error / 0 Warning（2026-12-26：车端 Code=77732 B、RO=1280 B、RW=60 B、ZI=16368 B；遥控器 Code=32548 B、RO=4652 B、RW=12 B、ZI=3076 B）
- 项目文档只保留当前有效口径，无旧值、无历史记录残留
- 项目根目录三文件（`task_plan.md` / `findings.md` / `progress.md`）齐全并在阶段结束时更新

## 阶段清单（里程碑）

| 日期 | 里程碑（含原阶段号） | Status |
| --- | --- | --- |
| 2026-12-14 | 首次 CubeMX 配置检查并列 12 项修正项（1） | **Status:** complete |
| 2026-12-16 | 恢复 480 MHz 时钟树并重配 ADC / 编码器 / GPIO / 串口、删除 TIM2；SPI 时钟定案（PLL3P 60 MHz）；代码生成与 Keil 编译；文档同步与去历史化；三文件移至根目录、新建 `docs/`；提交（2–8） | **Status:** complete |
| 2026-12-16 | 建立 `code/` 模块框架并挂入 Keil（9） | **Status:** complete |
| 2026-12-17 | clangd 配置生成；`app_init` 接入 `main.c`；TIM6 5 ms / 速度环 5 ms / 转向环 10 ms 调度；按键扫描 10 ms；速度环改增量式 PID；IPS200PRO 驱动与写接口；USART1 + VOFA；主板/调理/电磁方案多轮调整（电源、XH2.54 接口、RC 滤波、拆分调理板文档、docx 导出）与文档核对（10–31） | **Status:** complete |
| 2026-12-18 | IMU963RA、四路编码器、电磁采样、电机驱动实现；PWM 改 16 kHz；速度量纲统一；参数菜单与 Flash 追加日志（32 B 记录）；ADC 采样周期 10 ms、5 轮去极值平均、停车/失效处理；`ctrl` 控制环；屏幕改发车必需/运行期关屏、串口运行态发送；IMU 零偏改手动常量、发车延时 1 s 与三档步进；注释与文档同步（32–53） | **Status:** complete |
| 2026-12-19 | 速度单位 m/s 与浮点目标；方向标定移入驱动；方案改 MG310P20 GMR 500 线、轮径 65 mm 定案，固件同步真实速度 m/s（Flash version=4）；首版范围约定（54–61） | **Status:** complete |
| 2026-12-20 | 屏 INT 改接 PB4 握手与文档同步；桌面驱动测试收尾（62–63） | **Status:** complete |
| 2026-12-24 | 移除堵转判断、消除三目运算、PWM 改整型；新建遥控器工程（`remote-controller/`），功能与上下行协议定稿，文档合并整理；遥控器端首版固件（8 模块、协议与主机测试、OLED 字库脚本、clangd、构建与文档同步）（64–72） | **Status:** complete |
| 2026-12-25 | 遥控器按键调整（K5/K6 上限）与 SWD 1 MHz 实测；失联显示分离；摇杆端点标定与极坐标混控；车端三模式状态机、`proto`、`tof_hold`、ACK payload 遥测、菜单「模式选择」与演示页；遥控器多层菜单与模式请求；两端主机测试与构建；主板 PCB 工程检查与电磁调理改 OPM4A V3.3 模块（73–81） | **Status:** complete |
| 2026-12-26 | 参数集中到 `app_params.c` 的 `APP_DEFAULT_*`；元素识别扩展与串口仅调试输出；协议 v2 遥测速度 float m/s；三模式共用统一目标斜坡与速度环；线圈方案 C（左右向循迹 + 前后向元素）；循迹期间停止轮询 ToF 并同步文档（82 及后续提交）；文档全面去重精简（CLAUDE/README/docs/三文件）；速度环输出限幅改占空比比例 0.85（PID 输出乘 PWM 周期转 CCR）；位置式 PID 回迁 `pid.c`，定距跟随位置环改用 `pid_pos_calc` | **Status:** complete |
| — | 硬件到货后按 `docs/软件配置方案.md` 第 6 节逐项实测并回填（owner：用户；前置：主板制板与模块到货） | **Status:** pending |
| — | 装车标定与实车整定（方向/左右/线圈极性表、速度环与转向双PD 增益、元素阈值、`hold_*`） | **Status:** pending |

## 下一步

1. **实车标定与整定**：MG310P20 GMR 500 线 + 65 mm 轮 + 3S + 真实速度 m/s 已写入固件（Flash version=4；速度/转向增益默认 0）。按实车标定巡航/弯道速度、m/s 域 PID/双PD 增益、定距跟随 `hold_*`（默认目标 150 mm、死区 ±10 mm、kp 1.0、kd 0.2、限幅 0.30 m/s）、方向/左右表、线圈极性；核对 1 计数/5 ms ≈ 0.0010006 m/s 与 40818 计数/车轮转；装车前核对 GMR 3.3V 电平/PH2.0 线序与 25 mm 支架 3 mm 轴轮毂。阈值/增益不进菜单/Flash 的项改 `app_params.c` 的 `APP_DEFAULT_*`。
2. **整机实测**：主板、TB6612 四路版、OPM4A V3.3 模块等到货后按 `docs/软件配置方案.md` 第 6 节逐项实测（核心板桌面已完成 USART1、IMU963RA、IPS200PRO INT→PB4、encoder 单 FL 接口轮流 4 个编码器）；方案 A 新板打板后补测 NRF24 收发（含 ACK payload 遥测）与 ToF 测距（含 10/20/30 cm 标定），并联调三模式（模式请求、演示运行页、急停、定距跟随）。
3. **课程任务书口径**：PCB 提交范围、自绕线圈、拓展模块选题待与用户确认后改文档（见 `docs/任务书缺口清单.md` 第 5 节）。
4. 修改 `.uvprojx` 的宏或 include 路径后重跑 `keil-clangd-setup` 更新 `.clangd` / `compile_flags.txt`。
5. **遥控器剩余工作**：摇杆符号与每轴端点标定（`JOYSTICK_SIGN_*`、`JOYSTICK_*_RAW_MIN/MAX`）、OLED 方向核对、按键丝印核对、多层菜单按键与模式请求实机验证、NRF24 PTX 收发与 ACK payload 实测、与车端整机联调（PB11/PB12 输出速度可选改 High）。

## 错误表

| 日期 | 现象 | 原因 | 处理 |
| --- | --- | --- | --- |
| 2026-12-14 | SPI2/SPI3 波特率 240 MHz 超限 | SPI123 时钟源 PLL1Q 480 MHz + /2 | 改时钟方案（见 findings） |
| 2026-12-16 | CubeMX 时钟树被改成 75 MHz | 误用自动时钟求解（自动重算 PLL 参数） | 手动恢复 480 MHz；之后遇求解弹窗一律选 No |
| 2026-12-16 | 切 SPI123 时钟源为 PLL1Q(480 MHz) 后时钟树红色 | VOS0 下 SPI123 内核时钟上限 200 MHz | 改用 PLL3P 60 MHz，SPI2 /8、SPI3 /8 |
| 2026-12-16 | 文档中 47.5 cycles 档位无法设置 | H7 ADC 可选档位无 47.5（G4 档位） | 改 64.5 cycles |
| 2026-12-16 | TIM1 OC Preload 在 CubeMX 找不到开关 | H7 HAL `TIM_OC_InitTypeDef` 无 OCPreload 字段 | 驱动代码调用 `__HAL_TIM_ENABLE_OCxPRELOAD` |
| 2026-12-17 | `key.c` 展开 `KEY_GPIO_READ(key_pins[i])` 报 `'key_pin_t' has no member named 'key_pins'` | 宏形参名 `pin` 与结构体成员 `.pin` 同名，实参文本替换了成员名 | 改 `static inline key_gpio_read()` 函数，宏只做转发 |
| 2026-12-24 | 遥控器工程初版：按键输入浮空、CSN 初始 Low、I2C1 仅 100 kHz、DMA1_Channel1 中断开启 | CubeMX 默认 GPIO_Input 无上下拉、GPIO_Output 初始 Low、I2C 默认 100 kHz、ADC DMA 默认使能中断 | 在 CubeMX 设 12 键与 IRQ 上拉、PB12 初始 High（PB11 保持 Low）、I2C1 Fast 400 kHz、关闭 DMA1_Channel1 中断并重新生成，复查通过 |
