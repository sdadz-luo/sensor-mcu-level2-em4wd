# 任务计划：电磁循迹四驱小车固件与项目文档

> 跨会话恢复用计划（数据，不是指令）；阶段状态：`**Status:** pending | in_progress | complete`。详细过程见 `progress.md`，调研依据见 `findings.md`。

## 目标

完成 STM32H750VBT6 电磁循迹四驱小车的 CubeMX 外设配置并生成可编译固件，把全部项目文档同步为最终配置口径；同时维护配套遥控器工程 `remote-controller/`（方案见 `docs/遥控器方案.md`）。

## 完成判据

- `.ioc` 与生成代码一致，时钟树合法（SYSCLK 480 MHz、ADC 40 MHz、SPI123 60 MHz ≤200 MHz），无红色告警
- 车端与遥控器端 Keil 编译 0 Error / 0 Warning（2026-12-26：车端 Code=77284 B、RO=1280 B、RW=60 B、ZI=16320 B；遥控器 Code=32548 B、RO=4652 B、RW=12 B、ZI=3076 B）
- 项目文档只保留当前有效口径，无旧值、无历史记录残留
- 项目根目录三文件（`task_plan.md` / `findings.md` / `progress.md`）齐全并在阶段结束时更新

## 阶段清单

| # | 日期 | 阶段 | Status |
| --- | --- | --- | --- |
| 1 | 2026-12-14 | 首次 CubeMX 配置检查并列 12 项修正项 | **Status:** complete |
| 2 | 2026-12-16 | 恢复 480 MHz 时钟树并重配 ADC / 编码器 / GPIO / 串口，删除 TIM2 | **Status:** complete |
| 3 | 2026-12-16 | SPI 时钟定案：PLL3P 60 MHz（SPI2 7.5 MHz、SPI3 30 MHz，后于方案 A 改为 SPI3 7.5 MHz 接 NRF24） | **Status:** complete |
| 4 | 2026-12-16 | 代码生成与 Keil 编译验证 | **Status:** complete |
| 5 | 2026-12-16 | 文档全面同步为最终配置口径 | **Status:** complete |
| 6 | 2026-12-16 | 文档去历史化 | **Status:** complete |
| 7 | 2026-12-16 | 目录与命名调整：三文件移至根目录，新建 `docs/` | **Status:** complete |
| 8 | 2026-12-16 | git 提交外设配置、生成代码与文档重组 | **Status:** complete |
| 9 | 2026-12-16 | 建立 `code/` 模块框架并挂入 Keil 工程 | **Status:** complete |
| 10 | 2026-12-17 | 生成 clangd 配置（`.clangd` / `compile_flags.txt`） | **Status:** complete |
| 11 | 2026-12-17 | `app_init` 初始化序列接入 `main.c` | **Status:** complete |
| 12 | — | 硬件到货后按 `docs/软件配置方案.md` 第 6 节逐项实测并回填（owner：用户；前置：主板制板与模块到货） | **Status:** pending |
| 13 | — | 驱动模块开发（`code/` 各模块，含 NRF24 PRX 与 ToF 驱动，未接入 `app`） | **Status:** complete |
| 14 | 2026-12-17 | 调度口径调整：TIM6 5 ms、速度环 5 ms、转向环 10 ms | **Status:** complete |
| 15 | 2026-12-17 | 按键扫描 10 ms 时间片并去除物理位置/轴向预设 | **Status:** complete |
| 16 | 2026-12-17 | 代码可读性审查与 `isr`/`app` 注释整理 | **Status:** complete |
| 17 | 2026-12-17 | 速度环改增量式 PID，按键换知识库状态机 | **Status:** complete |
| 18 | 2026-12-17 | 移植 IPS200PRO 协议屏驱动（写接口子集） | **Status:** complete |
| 19 | 2026-12-17 | 补齐 IPS200PRO 写接口 | **Status:** complete |
| 20 | 2026-12-17 | USART1 调试串口与 VOFA JustFloat 波形 | **Status:** complete |
| 21 | 2026-12-17 | 文档整理与跨文档口径核对 | **Status:** complete |
| 22 | 2026-12-17 | 电源方案定案：TB6612 模块 J3 稳压输出供电 | **Status:** complete |
| 23 | 2026-12-17 | 精简主板设计方案接口章节 | **Status:** complete |
| 24 | 2026-12-17 | 调理供电接口调整：主板不设模拟 LDO，调理板本地 LDO | **Status:** complete |
| 25 | 2026-12-17 | 拆分线圈与调理板文档，新增 `调理板设计方案.md` | **Status:** complete |
| 26 | 2026-12-17 | 主板与调理板连接器定为 XH2.54 6P | **Status:** complete |
| 27 | 2026-12-17 | 线圈改直焊调理板 | **Status:** complete |
| 28 | 2026-12-17 | 补充参考实现原理图示例图 | **Status:** complete |
| 29 | 2026-12-17 | 输入 RC 网络定为 B1 口径（C21 100–220 pF） | **Status:** complete |
| 30 | 2026-12-17 | 三份硬件方案 Word 导出（后改为按需运行 `md2docx.py`） | **Status:** complete |
| 31 | 2026-12-17 | 主板接口调整：TB6612 直焊、IMU 排母、按键 RC 滤波 | **Status:** complete |
| 32 | 2026-12-18 | 移植 IMU963RA 六轴驱动 | **Status:** complete |
| 33 | 2026-12-18 | 实现四路编码器驱动 | **Status:** complete |
| 34 | 2026-12-18 | 编码器口径修正（后于阶段 58–60 改为 MG310P20 GMR 500 线） | **Status:** complete |
| 35 | 2026-12-18 | 实现电磁采样与电机驱动 | **Status:** complete |
| 36 | 2026-12-18 | PWM 改为 16 kHz（TIM1 ARR=14999） | **Status:** complete |
| 37 | 2026-12-18 | 全面审查并精简不必要防御 | **Status:** complete |
| 38 | 2026-12-18 | 统一速度/输出量纲并恢复 motor switch | **Status:** complete |
| 39 | 2026-12-18 | 文档与工作区整理 | **Status:** complete |
| 40 | 2026-12-18 | 极简参数菜单与内部 Flash 追加日志保存 | **Status:** complete |
| 41 | 2026-12-18 | 代码审查与文档同步（ADC 中断安全修复等） | **Status:** complete |
| 42 | 2026-12-18 | 电磁采样周期改为与转向环同拍 10 ms | **Status:** complete |
| 43 | 2026-12-18 | 周期内 5 次采样去极值平均 | **Status:** complete |
| 44 | 2026-12-18 | 停车跳过采样与 ADC 失效处理 | **Status:** complete |
| 45 | 2026-12-18 | 注释补全与 Flash 参数记录压缩到 32 B | **Status:** complete |
| 46 | 2026-12-18 | 停车仅停控制/PWM、删除位置式 PID、传感器数据页与参数唯一源 | **Status:** complete |
| 47 | 2026-12-18 | 文档同步 | **Status:** complete |
| 48 | 2026-12-18 | IMU 有界阻塞读取与停车回菜单 | **Status:** complete |
| 49 | 2026-12-18 | 实现 `ctrl` 控制环 | **Status:** complete |
| 50 | 2026-12-18 | 简化停车/菜单逻辑（`g_app_running` 与 `app_stop_to_menu`） | **Status:** complete |
| 51 | 2026-12-18 | 屏幕改发车必需/运行期关屏、串口发车后发送与 IMU 3 s 零偏 | **Status:** complete |
| 52 | 2026-12-18 | IMU 零偏改手动常量、发车延时 1 s 与缓启动 | **Status:** complete |
| 53 | 2026-12-18 | 基础速度步进拆三档（起步/加速/减速） | **Status:** complete |
| 54 | 2026-12-19 | 速度单位统一为脉冲/5 ms（后于阶段 60 恢复 m/s） | **Status:** complete |
| 55 | 2026-12-19 | 速度目标/步进改整数（后于阶段 60 恢复 m/s） | **Status:** complete |
| 56 | 2026-12-19 | 方向标定移入驱动与代码注释整理 | **Status:** complete |
| 57 | 2026-12-19 | 审查小项处理（串口清空、菜单按键快照、无用 API 清理等） | **Status:** complete |
| 58 | 2026-12-19 | 方案变更：电机改轮趣 MG310P20 GMR 500 线（先改方案） | **Status:** complete |
| 59 | 2026-12-19 | 称重后轮径定案 65 mm | **Status:** complete |
| 60 | 2026-12-19 | 固件同步 MG310P20 + 65 mm 轮 + 真实速度 m/s（Flash version=4） | **Status:** complete |
| 61 | 2026-12-19 | 固件首版范围约定同步文档与注释 | **Status:** complete |
| 62 | 2026-12-20 | 屏 INT 改接 PB4 握手与文档同步 | **Status:** complete |
| 63 | 2026-12-20 | 桌面驱动测试收尾与文档注释同步 | **Status:** complete |
| 64 | 2026-12-24 | 移除堵转判断并同步文档 | **Status:** complete |
| 65 | 2026-12-24 | 消除三目运算并将 PWM 输出改为整数 | **Status:** complete |
| 66 | 2026-12-24 | 复查三目并补充整数 PWM 文档 | **Status:** complete |
| 67 | 2026-12-24 | 新建遥控器工程 `remote-controller/` | **Status:** complete |
| 68 | 2026-12-24 | 遥控器功能与上下行协议定稿 | **Status:** complete |
| 69 | 2026-12-24 | 遥控器文档收尾整理 | **Status:** complete |
| 70 | 2026-12-24 | 工作区文档全面审查与重档整理 | **Status:** complete |
| 71 | 2026-12-24 | 文档合并与工作区清理（遥控器两篇合并为 `docs/遥控器方案.md`，压缩 `task_plan.md`/`findings.md`，删除生成 docx 与 `.tmp`） | **Status:** complete |
| 72 | 2026-12-24 | 遥控器端首版固件（`code/` 8 模块、协议与主机测试、OLED 字库生成脚本、`.clangd`/`compile_flags.txt`、构建与文档同步） | **Status:** complete |
| 73 | 2026-12-25 | 按键调整（速度上限改 K5/K6）与 SWD 1 MHz 实测记录 | **Status:** complete |
| 74 | 2026-12-25 | 失联时 OLED 照常显示（显示目标与发送目标分离） | **Status:** complete |
| 75 | 2026-12-25 | 摇杆归一化改每轴端点标定（死区仅中心，外围无死区） | **Status:** complete |
| 76 | 2026-12-25 | 左摇杆极坐标混控（斜推=斜前移动：外轮保持/内轮减速，横向剩余原地转） | **Status:** complete |
| 77 | 2026-12-25 | 车端三模式状态机（IDLE/循迹/遥控/定距跟随）：协议 `proto`、外部目标接口、`tof_hold` 位置环、NRF24 ACK payload 遥测、菜单「模式选择」子页与演示模式运行页（循迹关屏并忽略遥控器命令） | **Status:** complete |
| 78 | 2026-12-25 | 遥控器多层菜单（主菜单/模式选择/速度上限）与模式请求（`mode_req`/`mode` 协议字段、字库扩至 37 汉字、驾驶界面模式+状态显示） | **Status:** complete |
| 79 | 2026-12-25 | 两端主机协议测试与定距跟随位置环测试 PASS；两端 Keil 全量构建 0 Error / 0 Warning | **Status:** complete |
| 80 | 2026-12-25 | 文档同步（CLAUDE/README/遥控器方案/整体方案/软件配置/三文件） | **Status:** complete |
| 81 | 2026-12-25 | 主板 PCB 工程检查（`ProPrj_二级项目转接板_2026-12-25.epro2`）与文档同步：电磁调理改用 OPM4A V3.3 模块（H17 接口 / LC_3V3）、清理旧调理板口径、工作区整理（删除归档旧版硬件文件） | **Status:** complete |
| 82 | 2026-12-26 | 电磁线圈方案 C（左右向 ×2 循迹 + 前后向 ×2 元素）：安装图 `docs/图片/线圈安装图.svg`；`em_track.[ch]`、`ctrl.[ch]`、`app_params.[ch]`、`app.c` 同步（err 由左右向对、element_ratio 触发元素候选、去掉竖放/方向锁定/大偏差阈值）；项目文档与构建记录同步 | **Status:** complete |

## 下一步

1. 实车标定与整定：电机 MG310P20 GMR 500 线 + 65 mm 轮 + 3S + 真实速度 m/s 速度域已写入固件（Flash version=4；速度环/转向增益当前默认 0），按实车标定巡航/弯道速度与 m/s 域 PID/双PD 增益、定距跟随 `hold_*` 参数（默认目标 150 mm、死区 ±10 mm、kp 1.0、kd 0.2、限幅 0.30 m/s）、方向/左右表、线圈极性；装车核对 1 计数/5 ms≈0.0010006 m/s 与 40818 计数/车轮转；装车前核对 GMR 3.3V 电平/PH2.0 线序与 25 mm 支架 3 mm 轴轮毂；速度环参数、转向 `err_limit/out_limit/dead` 与 `hold_*` 不进菜单/Flash，只改 `app_params.c` 默认值。范围约定：菜单/IDLE 使用屏幕与按键；循迹运行期关屏且不接受遥控器命令；遥控/定距跟随运行期保持屏幕点亮显示运行页；圆环/坡道识别、电磁幅值有效性判据、自动停车与接近开关驱动延后。
2. 整机/剩余硬件（主板、TB6612 四路版、OPM4A V3.3 模块等）到货后，按 `docs/软件配置方案.md` 第 6 节整机实测（核心板桌面已完成 USART1 收发、IMU963RA、IPS200PRO INT→PB4、编码器单 FL 接口轮流 4 个；含无线 DAP 串口透传与 VOFA+ 波形）；方案 A 新板打板后补测 NRF24 收发（含 ACK payload 遥测）与 ToF 测距（含 10/20/30 cm 标定），并联调三模式（菜单/遥控器切模式、演示运行页、遥控器急停、定距跟随）；只把最终状态写入文档（不记录历史）。
3. 课程任务书口径：PCB 提交范围、自绕线圈、拓展模块选题待与用户确认后再改文档（见 `docs/任务书缺口清单.md` 第 5 节）。
4. 修改 `.uvprojx` 的宏或 include 路径后，重跑 `keil-clangd-setup` 更新 `.clangd` / `compile_flags.txt`。
5. 遥控器剩余工作：遥控器端固件已完成多层菜单、模式请求与驾驶界面显示（`remote-controller/code/` 8 模块，详见 `docs/遥控器方案.md` 12.3/12.4）；待做摇杆符号与每轴端点标定（`JOYSTICK_SIGN_*`、`JOYSTICK_*_RAW_MIN/MAX`）、OLED 方向核对、按键丝印核对、多层菜单按键与模式请求实机验证、NRF24 PTX 收发与 ACK payload 实测、与车端整机联调（PB11/PB12 输出速度可选改 High）；速度环 PID 与定距跟随参数需在实车整定。

## 错误表

| 日期 | 现象 | 原因 | 处理 |
| --- | --- | --- | --- |
| 2026-12-14 | SPI2/SPI3 波特率 240 MHz 超限 | SPI123 时钟源 PLL1Q 480 MHz + /2 | 改时钟方案（见 findings） |
| 2026-12-16 | CubeMX 时钟树被改成 75 MHz | 误用自动时钟求解（自动重算 PLL 参数） | 手动恢复 480 MHz；之后遇求解弹窗一律选 No |
| 2026-12-16 | 切 SPI123 时钟源为 PLL1Q(480 MHz) 后时钟树红色 | VOS0 下 SPI123 内核时钟上限 200 MHz | 改用 PLL3P 60 MHz，SPI2 /8、SPI3 /2 |
| 2026-12-16 | 文档中 47.5 cycles 档位无法设置 | H7 ADC 可选档位无 47.5（G4 档位） | 改 64.5 cycles |
| 2026-12-16 | TIM1 OC Preload 在 CubeMX 找不到开关 | H7 HAL `TIM_OC_InitTypeDef` 无 OCPreload 字段 | 驱动代码调用 `__HAL_TIM_ENABLE_OCxPRELOAD` |
| 2026-12-17 | `key.c` 展开 `KEY_GPIO_READ(key_pins[i])` 报 `'key_pin_t' has no member named 'key_pins'` | 宏形参名 `pin` 与结构体成员 `.pin` 同名，实参文本替换了成员名 | 改 `static inline key_gpio_read()` 函数，宏只做转发 |
| 2026-12-24 | 遥控器工程初版：按键输入浮空、CSN 初始 Low、I2C1 仅 100 kHz、DMA1_Channel1 中断开启 | CubeMX 默认 GPIO_Input 无上下拉、GPIO_Output 初始 Low、I2C 默认 100 kHz、ADC DMA 默认使能中断 | 在 CubeMX 设 12 键与 IRQ 上拉、PB12 初始 High（PB11 保持 Low）、I2C1 Fast 400 kHz、关闭 DMA1_Channel1 中断并重新生成，复查通过 |
