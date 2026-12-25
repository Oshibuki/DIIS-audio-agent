# P0 Coding Agent Prompt：项目基线与只读调查

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[使用方式](#使用方式) · [必读](#必读) · [目标](#目标) · [前置检查](#前置检查) · [任务（按序，一次一个验收目标）](#任务按序一次一个验收目标) · [交付物](#交付物) · [特别约束](#特别约束) · [验收](#验收) · [结束动作](#结束动作)

## 使用方式

先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。

## 必读

[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P0 Plan](../lifecycle/P0/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P0/01-INPUT-AND-DEPENDENCIES.md)。

## 目标

确认实际环境和工程条件，不修改任何现有项目。

## 前置检查

依赖：无。若前置未验收，停止并报告 BLOCKED。

## 任务（按序，一次一个验收目标）

1. 调查 OS、Kernel、PipeWire、音频设备
2. 调查 CPU、RAM、GPU、网络
3. 审计现有仓库（含 Chotu，只读）
4. 盘点依赖与许可证、可用模型和服务

## 交付物

- 环境调查报告
- 源码调查报告
- 依赖与许可证报告
- 硬件能力报告
- 风险登记表
- 项目基线

## 特别约束

全程只读。禁止在现有仓库内创建任何文件；报告写到独立目录。建议命令：`uname -a`、`cat /etc/os-release`、`pipewire --version`、`wpctl status`、`pw-dump`、`lscpu`、`free -h`、`git -C <repo> status`。不要录音。

## 验收

- 六份报告齐全且每条结论有证据
- 仓库 git status 调查前后一致
- OQ-01、OQ-02 已回答或标 BLOCKED
测试：文档审查（无独立 Test ID）。

## 结束动作

填写 lifecycle/P0/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。
