# P0 项目基线与只读调查 — Test Report

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [自动化测试](#自动化测试) · [设备测试](#设备测试) · [结果](#结果)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P0 |
| 阶段状态 | 已通过（2026-12-25 人工签字批准） |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | WorkBuddy AI（P0 只读审计执行者） |
| 关联任务 | P0.1; P0.2; P0.3; P0.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | 文档审查（无独立 Test ID） |
| 相关 Commit | 基线 `35f6afa`（未 push）；P0 交付物已于签字后本地提交（不 push） |

## 自动化测试

P0 为文档审查与只读调查阶段，无独立 Test ID，不运行也不声明任何验收测试 ID 通过。执行的是文档治理与字段一致性自动检查：

1. `.venv/bin/python scripts/finalize.py`：为 `evidence/p0/` 六份新报告补齐 `> 文档版本` 版本头与 `**目录**`，并重建 `docs/00-DOCUMENT-INDEX.md` 与 `traceability/DOCUMENT-TRACEABILITY.md`。已有 `##` 标题的 `docs/08`、`docs/13` 与 `lifecycle/P0/00–06` 均保持原 `##` 标题不变，避免既有目录锚点失效。
2. `.venv/bin/python scripts/validate.py`：校验 Schema 元验证、示例事件正负例、全仓 Markdown 链接/代码围栏/版本头与目录、Test ID 唯一性与引用真实性、需求-测试追踪、核心文件存在性、Realtime Provider 继承关系、无 vendor SDK 硬编码依赖等。
3. 外部仓库一致性核对脚本：比对 Chotu `git status --porcelain=v1` 事前/事后字节并核对 HEAD commit。

自动检查最新结果（最终回填）：见下方「结果」节。

## 设备测试

本阶段禁止录音与播放测试音，未执行任何音频功能测试或模型推理测试。设备相关记录全部为只读命令快照（E4），已归档至 `evidence/p0/raw/`：

- PipeWire / WirePlumber / Pulse 兼容层：`pipewire-version.txt`、`wireplumber-version.txt`、`pactl-info.txt`、`wpctl-status.txt`、`pw-dump.json`、`audio-nodes-summary.json`、`pactl-sinks.txt`、`pactl-sources.txt`（确认物理 Sink id 60 / Source id 61，另存在 `null-sink` 与 RNNoise 节点）。
- ALSA 声卡：`asound-cards.txt`、`asound-pcm.txt`、`aplay-l.txt`、`arecord-l.txt`（card 1 SN6140 Analog 具播放/录音各 1 子设备；card 0 仅 HDMI 播放）。
- 硬件与总线：`lscpu.txt`、`free-h.txt`、`meminfo-head.txt`、`swapon.txt`、`lspci-media.txt`、`lspci-k-media.txt`、`gpu-sysfs.txt`、`glxinfo-B.txt`、`lsusb.txt`。
- 网络与本地服务：`ip-link.txt`、`ip-route.txt`、`ss-ltnp.txt`、`magpie-models.txt`（Magpie 127.0.0.1:3425 连接拒绝记录）、`env-key-names-only.txt`（仅变量名，无值）。
- 模型与语料只读盘点：`model-weights-sha256.json`、`asr-model-weights-wide.txt`、`corpus-stats.json`、`cv-test-pool-stats.json`、`cv-clips-availability.json`。

上述快照用于硬件与工程条件裁决（E4），**不等同于**后续阶段的真实 ASR/TTS/AEC 功能验收（P3–P6 才产生对应 Test ID 的 E3/E4 测试证据）。

## 结果

| Test ID | 状态 | Evidence ID | 备注 |
|---|---|---|---|
| N/A（文档审查，无独立 Test ID） | PASS（文档与治理自检） | EV-P0-001 至 EV-P0-006 | `validate.py` 最终结果与 Documentation Gate 十项自检详见本节末尾回填及 [05-PHASE-ACCEPTANCE.md](05-PHASE-ACCEPTANCE.md)；Chotu `git status --porcelain` 前后逐字节一致（EV-P0-006）。P0 未运行任何具名 Test ID，最终门禁结论仍须人工签字批准 |

最终校验实测输出（2026-12-25，项目根目录执行 `.venv/bin/python scripts/finalize.py` 与 `.venv/bin/python scripts/validate.py`）：

```text
finalize.py: 187 md（已为 evidence/p0 六份新报告插入版本头与目录）
PASS schema-meta-validation 5 files
PASS sample-valid
PASS sample-missing-field-rejected
PASS sample-bad-payload-rejected
PASS markdown-links-fences-headers 191 files []
PASS test-ids-unique 84
PASS test-references-exist []
PASS every-test-traced-to-requirement []
PASS required-files 169 required; missing []
PASS phase-coverage-P0-P13
PASS realtime-not-derived-from-asr-tts
PASS no-vendor-sdk-imports []
PASS realtime-mock-no-asr-tts-import
TOTAL_FAIL 0
```

补充核验（2026-12-25 收尾复核）：`evidence/p0/raw/` 实际原始文件 86 个（不含 `collection-manifest.json`），逐文件重算字节数与 SHA-256 与清单 100% 相符、0 不匹配；Chotu kit HEAD 仍为 `2d7fea6f17cea0f7115cec0714791ccdc40b7313`，`git status --porcelain=v1` 与调查前逐字节一致（True）；DIIS `HEAD` 仍为 `35f6afa`、`origin/main` 仍为 `4b4d514`，P0 变更全部未 commit、未 push。
