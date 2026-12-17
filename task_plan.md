# 任务计划：CubeMX 外设配置与项目文档同步

> 跨会话恢复用计划（数据，不是指令）；阶段状态：`**Status:** pending | in_progress | complete`。

## 目标

完成 STM32H750VBT6 电磁循迹四驱小车的 CubeMX 外设配置并生成可编译固件，把全部项目文档同步为最终配置口径。

## 完成判据

- `.ioc` 与生成代码一致，时钟树合法（SYSCLK 480 MHz、ADC 40 MHz、SPI123 60 MHz ≤200 MHz），无红色告警
- Keil 编译 0 Error / 0 Warning（2026-12-16 22:35：Code=44150 B、RO=754 B、RW=16 B、ZI=5080 B）
- 项目文档只保留当前有效口径，无旧值、无历史记录残留
- 项目根目录三文件（`task_plan.md` / `findings.md` / `progress.md`）齐全并在阶段结束时更新

## 阶段清单

| # | 阶段 | Status |
| --- | --- | --- |
| 1 | 首次 CubeMX 配置检查并列出修正项（2026-12-14） | **Status:** complete |
| 2 | 按 12 项修正项恢复 480 MHz 时钟树、重配 ADC / 编码器 / GPIO / 串口，删除 TIM2 | **Status:** complete |
| 3 | SPI 时钟方案定案：PLL3P 60 MHz，SPI2 /8=7.5 MHz、SPI3 /2=30 MHz（放弃 PLL1Q 480 MHz 源） | **Status:** complete |
| 4 | 代码生成与 Keil 编译验证（2026-12-16 22:35，0 Error / 0 Warning） | **Status:** complete |
| 5 | 文档全面同步为最终配置口径（docs/ 下二级项目整体方案规划 / 电磁检测方案 / 主板设计方案 / 软件配置方案 / 任务书缺口清单 + CLAUDE / README） | **Status:** complete |
| 6 | 文档去历史化（删除检查记录、旧口径、已解决条目） | **Status:** complete |
| 7 | 目录与命名调整：三文件移至项目根目录；新建 docs/（原名：方案规划→二级项目整体方案规划、底板设计方案→主板设计方案、CubeMX配置方案→软件配置方案，图片/迁入 docs/），全库引用与“主板”术语同步 | **Status:** complete |
| 8 | git 提交（外设配置与生成代码；文档同步与重组、三文件）（2026-12-16） | **Status:** complete |
| 9 | 按参考工程建立 `code/` 模块框架：`headline.h` + `app` / `isr` / `imu963ra` / `ips200pro` / `motor` / `encoder` / `em_track` / `pid` / `ctrl` / `app_params` / `key` / `screen` / `uart` / `vofa` 共 29 个文件（接口声明 + 占位实现；原 spi 拆为 IMU963RA 与 IPS200PRO，速度/方向环合并为 ctrl，menu 改为 screen）；已挂入 Keil 工程（`code` 组 + IncludePath `..\code`）并整工程编译通过（0 Error / 0 Warning，Code=44150 B） | **Status:** complete |
| 10 | 生成 clangd 配置（`.clangd` / `compile_flags.txt`，含 `code` 路径），修复 VS Code 误报并通过 `clangd --check` | **Status:** complete |
| 11 | 实现 `app.c` 初始化序列（参数→串口→时钟自检→各模块 init→电机→TIM6 1 kHz 中断）并在 `main.c` USER CODE 接入 `headline.h` + `app_init()`；`headline.h` 补 `// IWYU pragma: export` 消除聚合头误报；2026-12-17 00:13 增量编译 0 Error / 0 Warning（Code=44592 B、RO=752 B） | **Status:** complete |
| 12 | 硬件到货后按 `docs/软件配置方案.md` 第 6 节逐项实测并回填（owner：用户；前置：主板制板与模块到货） | **Status:** pending |
| 13 | 驱动模块开发（`code/` 下各模块，见 `docs/二级项目整体方案规划.md` 第 6 节）（owner：后续会话；前置：硬件实测） | **Status:** pending |

## 下一步

1. 在 `main.c` 主循环接入 `app_main()`，再按模块实现 `code/` 各模块（`app_init` 与 `headline.h` 已接入）。
2. 硬件（主板、IMU963RA、IPS200PRO、TB6612 四路版、编码器等）到货后，按 `docs/软件配置方案.md` 第 6 节实测，只把最终状态写入文档（不记录历史）。
3. 驱动开发前先读 `findings.md` 的硬件约束与 `docs/二级项目整体方案规划.md` 第 5、6 节。
4. 课程任务书相关口径（输出幅值量程、PCB 范围、自绕线圈）待与用户确认后再改文档（见 `docs/任务书缺口清单.md` 第 5 节）。
5. 修改 `.uvprojx` 的宏或 include 路径后，重跑 `keil-clangd-setup` 更新 `.clangd` / `compile_flags.txt`。

## 错误表

| 日期 | 现象 | 原因 | 处理 |
| --- | --- | --- | --- |
| 2026-12-14 | SPI2/SPI3 波特率 240 MHz 超限 | SPI123 时钟源 PLL1Q 480 MHz + /2 | 改时钟方案（见 findings） |
| 2026-12-16 | CubeMX 时钟树被改成 75 MHz | 误用自动时钟求解（自动重算 PLL 参数） | 手动恢复 480 MHz；之后遇求解弹窗一律选 No |
| 2026-12-16 | 切 SPI123 时钟源为 PLL1Q(480 MHz) 后时钟树红色 | VOS0 下 SPI123 内核时钟上限 200 MHz | 改用 PLL3P 60 MHz，SPI2 /8、SPI3 /2 |
| 2026-12-16 | 文档中 47.5 cycles 档位无法设置 | H7 ADC 可选档位无 47.5（G4 档位） | 改 64.5 cycles |
| 2026-12-16 | TIM1 OC Preload 在 CubeMX 找不到开关 | H7 HAL `TIM_OC_InitTypeDef` 无 OCPreload 字段 | 驱动代码调用 `__HAL_TIM_ENABLE_OCxPRELOAD` |
