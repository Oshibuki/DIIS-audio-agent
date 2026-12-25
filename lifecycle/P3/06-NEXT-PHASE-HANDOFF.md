# P3 Linux Audio POC — Next Phase Handoff

> 文档版本 0.3.0 ｜ 状态：已通过（人工批准，2026-12-25） ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [交接给 P4 与 P5](#交接给-p4-与-p5)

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
| 相关 Commit | T1–T7 本地 commit `1c22043`..`e9e2c1d`；T8a/T8b/T9/T10 随本次签字本地 commit（均不 push） |

## 交接给 P4 与 P5

状态：**交接已生效**——`lifecycle/P3/05-PHASE-ACCEPTANCE.md` 已于 2026-12-25 获项目负责人人工签字批准，P3 本地 commit 完成（不 push），按 ADR-012 `P4` 与 `P5` 可并行开工。

| 项 | 内容 |
|---|---|
| 已完成 | P3.1–P3.4 全量：`IDeviceBackend` 注入接缝 + `FakeDeviceBackend`；UDS 控制面（SO_PEERCRED/0700/长度前缀帧/schema_revision=1 握手）；memfd + SCM_RIGHTS + mmap 采集数据面（C++ 消费进程）；`AudioClock` 单调纳秒/采样游标/漂移 ppm；`AudioSource` 状态机/generation 门/退避重连；`CapturePipeline` 断连标记（含 `ring.dropped()` 比较）；2 s 播放暂存 + 幂等 `explicit_stop` + CLI（ACK 明确 `physical_silence=false`）；**T8a `PipeWireDeviceBackend`**（稳定 `node.name` 绑定、格式协商、registry 热插拔主动重连、xrun 如实记录）与 `diis_pipewire_capture_cli`；**T8b Profile V 一键验收脚本**与独立 `hotplug-evidence.schema.json`；**T9 E4 证据** EV-AUD-001/002/004/005；`TEST-AUD-001..006` 全 PASS |
| 未完成与已知问题 | **无物理 USB 声卡**：`TEST-AUD-004` 按 ADR-017 Profile V 判定 `PASS (Profile V per ADR-017)`，**Profile U physical USB: NOT COVERED (no hardware)**；RK-18 保持 Open（物理 USB 热插拔未实测 + P6 耳机低回声增量硬件未确认），P13 Release Notes / Known Issues 须显著披露；P4 入口 sherpa 头文件报批（RK-14）、P6 WebRTC APM dev、P8 Magpie 启动与 `model` 手动指定、P11 `claude-agent-acp` 安装仍按各阶段入口报批 |
| 下阶段输入 | P2 冻结契约 `schemas/diis-v0.3.schema.ts` + 5 个 JSON Schema；P3 音频后端 `native/audio-worker/`、`diis_pipewire_capture_cli` 与 `scripts/acceptance/`；`docs/03`、`docs/05`、`docs/11`、`docs/17`、`adr/ADR-008`/`ADR-011`/`ADR-017`/`ADR-018`；P0 硬件报告（`evidence/p0/04`）；E4 音频证据（`evidence/audio/EV-AUD-001..006.md`） |
| 更新清单 | 签字同步完成：`docs/10` P3→已通过、P4/P5→可并行推进；`README.md`、`docs/14`、`AGENTS.md` 的「当前阶段状态：」行同步为「P0、P1、P2、P3 已通过；P4、P5 可并行推进；P6–P13 未开始」（见 `docs/15` 阶段状态同步规则）；`docs/13` Evidence Ledger 登记 EV-AUD-001/002/004/005；`docs/11` 六项结果状态与 Evidence ID 已回填；`docs/00-DOCUMENT-INDEX.md` 与 `traceability/DOCUMENT-TRACEABILITY.md` 由 `finalize.py` 重建 |

P4/P5 实施提示（源自 P3 实现）：
1. **音频后端已就绪**：`PipeWireDeviceBackend` 按稳定 `node.name` 绑定（禁写死数字 ID 60/61/73），`DIIS_BUILD_PIPEWIRE_BACKEND=ON` 仅在目标机启用，CI 用 `FakeDeviceBackend`（DEC-P3-001/003）；音频采集数据面为 PCM 经 memfd SPSC ring，绝不进入 JSON 帧。
2. **诚实证据口径**：E3 自动化测试不得冒充 E4 目标设备实测；`TEST-AUD-004` 的 Profile V / Profile U 分离与 `hotplug_profile` 标签须沿用（ADR-017/ADR-018），raw 逐帧 JSONL 入 `evidence/audio/raw/`、原始 PCM 不入 git。
3. **治理门禁**：`validate.py` 的 `phase-status-sync` / `no-stale-status-phrases` 为每阶段门禁必过项，状态变动须在同一提交内同步四份镜像。
