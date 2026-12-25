# P0 项目基线与只读调查 — Next Phase Handoff

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [交接给 P1](#交接给-p1)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P0 |
| 阶段状态 | 已通过（2026-12-25 人工签字批准，P1 已可启动） |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | WorkBuddy AI（P0 只读审计执行者） |
| 关联任务 | P0.1; P0.2; P0.3; P0.4 |
| 关联 ADR | ADR-010 至 ADR-016（见 [ADR 索引](../../adr/ADR-INDEX.md)） |
| 关联测试 | 文档审查（无独立 Test ID） |
| 相关 Commit | 基线 `35f6afa`（未 push）；P0 完成 commit 在签字后执行（本地提交，hash 见 Issue #1 评论，不 push） |

## 交接给 P1

状态：交接输入与风险清单已生成完毕，`05-PHASE-ACCEPTANCE.md` 已获项目负责人签字批准（2026-12-25），本交接正式生效。

| 项 | 内容 |
|---|---|
| 已完成 | P0.1–P0.4 全部只读调查任务；六份 P0 证据报告（`evidence/p0/01`–`06`）与 86 份原始快照及 SHA-256 清单；风险登记表扩充至 RK-19；关闭 OQ-01、OQ-02；OQ-14、OQ-09、OQ-10、OQ-03 已在设计评审阶段关闭。Chotu 外部仓库零改动已验证 |
| 未完成与已知问题 | ①P0 已人工签字并执行本地 commit（不 push，Issue #1 随提交关闭；`35f6afa` 为 P0 前基线）；②RK-01..RK-19 风险均仍 Open（RK-18 已选定 ADR-017 口径修订路线，物理 USB 覆盖仍缺）；③Magpie 网关当前未启动；④14M 基线 ASR 权重与 `/tmp/g2` sherpa 构建已清空、sherpa 头文件本机缺失；⑤确认无 USB 声卡（走 ADR-017 替代口径）、无 Gemini Key；⑥P6 所需 WebRTC APM dev 头文件缺失 |
| 下阶段输入 | P0 基线（`06-PROJECT-BASELINE.md`）；`docs/01`–`09`；ADR-001 至 ADR-017（含 ADR-017 替代判据随 P1 签字生效）；`docs/16-DEVELOPMENT-ROADMAP-AND-ACTION-PLAN.md`；P0 风险登记表（尤其 RK-03、RK-12、RK-13 对进程模型与内存预算的影响） |
| 更新清单 | 已完成：`docs/10` P0 改为「已通过」、P1 改为「进行中」，`lifecycle/P0/05` 已记录批准结论，`traceability/` 与 `docs/13` 含 EV-P0-001..007。随本地 commit 一并关闭 GitHub Issue #1（P1 的 Issue #2 在 P1 签字前保持 OPEN） |
| P1 必须吸收的事实修正（防假设回潮） | 1. **物理 RAM 可见量约 12.45 GiB**（非 16 GiB 全可用，3 GiB 预分给 780M 显存），快照可用 5.63 GiB：P1 资源预算与 `docs/09` 复核须按此基线区分「音频编排核心预算」与「独立模型进程预算」，明确 RK-03 的 350 MB 口径。<br>2. **默认 LLM 为 Magpie 云端上游**（`location: "cloud"`，模型无默认缺失拒启），P1 须把 `docs/01`、`docs/03`、`docs/04`、`docs/12` 中残留的 Lemonade/纯本地 LLM 或旧路径绝对硬编码表述清理为 ADR-014/016 口径。<br>3. **Agent 接入走通用 ACP v1 + 可移植 Profile**：本机 `codex-acp` 2.16.1 与 `codebuddy --acp` 已可用，Claude 需 `claude-agent-acp`（P11 报批安装）。<br>4. **TTS 进程模型**：LtVox 同进程不可重入（全局指针与 arena），P1 架构图与进程边界必须把 TTS 服务画为独立 OS 进程，DIIS 写自有桥接 TU 并基于 Apache-2.0 LtVox 上游源码，不复制 Chotu kit 源码。<br>5. **外部边界纪律**：任何时候不修改 Chotu kit（当前还有他人 5 个未提交修改和 `tools/soak/`），模型/依赖缓存禁放 `/tmp`（用 `${DIIS_ROOT}` 或配置的持久目录），配置文件跨用户名可移植（相对路径/`~`/`search_path`，ADR-016） |
| P1 之后最早的外部资源报批点（P0 仅预告，P1 不执行） | P3 的 `TEST-AUD-004`：用户已确认无 USB 声卡，走 ADR-017 Profile V（专用 PipeWire 虚拟节点替代判据，随 P1 门禁签字生效），Profile U 物理 USB 覆盖未覆盖不阻塞 P3，但 RK-18 与 P13 Known Issues 保留披露。P4 入口：报批补齐与所选 sherpa-onnx 版本匹配的官方 C/C++ 头文件；如需 14M 基线模型或解包更多 Common Voice 音频（持久目录）一并报批，并裁决 `zh-num`/`zh-mix` 合成/补录口径。P6 入口：报批 WebRTC APM dev 包（或先用 PipeWire echo-cancel 对照）及耳机增量验证。P11 入口：报批 `claude-agent-acp` 固定版本安装、启动 Magpie 并手动指定模型名 |
