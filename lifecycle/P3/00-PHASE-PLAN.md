# P3 Linux Audio POC — Phase Plan

> 文档版本 0.3.0 ｜ 状态：已通过（人工批准，2026-12-25） ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [目标](#目标) · [三泳道执行计划](#三泳道执行计划) · [任务](#任务) · [交付物](#交付物) · [风险](#风险) · [本阶段文档](#本阶段文档)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P3 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | WorkBuddy AI（P3 Linux Audio POC 实施执行者） |
| 关联任务 | P3.1; P3.2; P3.3; P3.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md)，含 [ADR-018](../../adr/ADR-018-PIPEWIRE-BACKEND-BINDING-AND-HOTPLUG-DESIGN.md) |
| 关联测试 | TEST-AUD-001, TEST-AUD-002, TEST-AUD-003, TEST-AUD-004, TEST-AUD-005, TEST-AUD-006 |
| 相关 Commit | T1–T7 `1c22043`..`e9e2c1d`；T8a/T8b/T9/T10 `32869a2`（本地，不 push） |

## 目标

稳定采集与播放；核心可在 Docker/CI 零 PipeWire 依赖构建并诚实记为 E3，真实设备验证在目标机产出 E4，P3 门禁绝不被 E3 冒充 E4 提前关闭（[DEC-P3-003/004](04-DEVIATIONS-AND-DECISIONS.md)）。

## 三泳道执行计划

按 [Issue #17](https://github.com/Oshibuki/DIIS-audio-agent/issues/17) 的三泳道拆分，通过 `IDeviceBackend` 注入接缝隔离：

| 泳道 | 范围 | 工单 | 证据等级 | 状态 |
|---|---|---|---|---|
| Docker / CI（可移植内核） | 内核骨架、UDS 控制面 IPC、memfd+SCM_RIGHTS 采集数据面、AudioClock/Sample Cursor、AudioSource 代次门/退避重连、CapturePipeline 断连标记、2 s 播放暂存+幂等 explicit_stop | P3-T1..T7（#18–#24） | E3 + E3 佐证 | 完成 |
| 目标机（PipeWire 适配层 + E4） | `PipeWireDeviceBackend`（稳定 `node.name` 绑定、格式协商、registry 热插拔主动重连、xrun 如实记录）、`diis_pipewire_capture_cli`、Profile V 一键验收脚本与独立证据 Schema、30 分钟采集与 10 循环热插拔 E4 实测 | P3-T8a/T8b/T9（#25–#27） | E4（本机虚拟节点级） | 完成 |
| 文档与门禁 | ADR-018、GLOSSARY、`docs/11/13`、三泳道计划/测试报告/验收/交接、Evidence Ledger、四份状态镜像同步、`finalize.py` + `validate.py`、人工签字 | P3-T10（#28） | Documentation Gate | 完成 |

说明：目标机无物理 USB 声卡，`TEST-AUD-004` 按 [ADR-017](../../adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md) 走 Profile V，标注 `PASS (Profile V per ADR-017)` 与 `Profile U physical USB: NOT COVERED (no hardware)`，RK-18 保持 Open；#17 作为 P3 总跟踪 issue 在 P3 门禁签字后随阶段 issue #4 一并关闭（2026-12-25）。

## 任务

- [x] PipeWire Adapter（`PipeWireDeviceBackend` + `diis_pipewire_capture_cli`，仅目标机 `DIIS_BUILD_PIPEWIRE_BACKEND=ON` 构建）
- [x] 连续采集与播放（30 min E4 采集 + 2 s 播放暂存与显式停止内核）
- [x] Audio Clock 与 Sample Cursor（单调纳秒/游标/漂移 ppm + 逐帧 +480 单调）
- [x] 热插拔（Profile V 10 循环销毁/重建，10/10 恢复、单次 ≤5 s、代次隔离）

## 交付物

- [x] PipeWire Adapter（`native/audio-worker/core/pipewire_device_backend.{h,cpp}`）
- [x] Capture（`CapturePipeline` + memfd SPSC ring + E4 采集 CLI）
- [x] Playback（`PlaybackController` + `diis_playback_cli`）
- [x] Audio Clock（`AudioClock`）
- [x] Hotplug（Profile V 脚本 + 独立证据 Schema + E4 证据）
- [x] Audio POC Report（[03-TEST-REPORT.md](03-TEST-REPORT.md)、[05-PHASE-ACCEPTANCE.md](05-PHASE-ACCEPTANCE.md)、[06-NEXT-PHASE-HANDOFF.md](06-NEXT-PHASE-HANDOFF.md)）

## 风险

设备时钟漂移；权限；**无物理 USB 声卡**导致 Profile U 物理热插拔未覆盖（RK-18 Open，P13 披露）。xrun 如实记录不美化。

## 本阶段文档

[ADR-018](../../adr/ADR-018-PIPEWIRE-BACKEND-BINDING-AND-HOTPLUG-DESIGN.md) 音频后端设计、Profile V 设备验收手册（`scripts/acceptance/profile-v-hotplug.sh`）、[03-TEST-REPORT.md](03-TEST-REPORT.md) 音频 POC 报告。
