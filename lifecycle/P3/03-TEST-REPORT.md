# P3 Linux Audio POC — Test Report

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [自动化测试](#自动化测试) · [设备测试](#设备测试) · [结果](#结果)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P3 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | WorkBuddy AI（P3 Linux Audio POC 实施执行者） |
| 关联任务 | P3.1; P3.2; P3.3; P3.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-AUD-001, TEST-AUD-002, TEST-AUD-003, TEST-AUD-004, TEST-AUD-005, TEST-AUD-006 |
| 相关 Commit | N/A |

## 自动化测试

C++ `ctest` 7/7 通过（core / ipc / shared_ring / clock / aud / source / playback）；Node 单测 10/10；`DIIS_BUILD_PIPEWIRE_BACKEND=ON` 目标机构建通过；`scripts/validate.py` TOTAL_FAIL 0。

## 设备测试

目标机 Deepin 25 / PipeWire 1.6.4 / `libpipewire-0.3` 1.6.4，无物理 USB 声卡（仅内置 HDA SN6140 Analog，Sink 60/Source 61）。30 分钟真实连续采集绑定物理源 `alsa_input.pci-0000_03_00.6.analog-stereo`；热插拔按 [ADR-017](../../adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md) Profile V 用专用虚拟节点 `diis-aud004-vsink` 的 10 循环销毁/重建，一键脚本 [profile-v-hotplug.sh](../../scripts/acceptance/profile-v-hotplug.sh) 快照并 trap 还原默认路由、断言无残留节点。逐帧原始 JSONL 存 `evidence/audio/raw/`，原始 PCM 不入 git。

## 结果

| Test ID | 状态 | Evidence ID | 备注 |
|---|---|---|---|
| TEST-AUD-001 | PASS (E4) | EV-AUD-001 | 连续采集 1805 s（≥30 min）180503 帧；未标记缺口=0、xrun=0（如实记录）、dropped=0 |
| TEST-AUD-002 | PASS (E4) | EV-AUD-002 | Sample Cursor 逐帧 +480 单调连续，违例=0 |
| TEST-AUD-003 | PASS (E3) | EV-AUD-003 | 沙箱自动化：阻塞 3 s 后首帧与二次溢出均标记（docs/11 不要求设备测试） |
| TEST-AUD-004 | PASS (Profile V per ADR-017) | EV-AUD-004 | 10/10 恢复、单次最大 0.0223 s ≤5 s、旧代接受 0、崩溃 0、默认路由还原、残留 0；**Profile U physical USB: NOT COVERED (no hardware)**（RK-18 Open） |
| TEST-AUD-005 | PASS (E3 + E4 本机 Profile V) | EV-AUD-005 | Fake + 目标机 PipeWire 10 循环 generation 1→11 递增、旧代接受 0；Profile U physical USB: NOT COVERED |
| TEST-AUD-006 | PASS (E3) | EV-AUD-006 | 沙箱自动化：容量 512 有界，PSS 增量 4164 KB ≤ 5 MB（docs/11 不要求设备测试） |
