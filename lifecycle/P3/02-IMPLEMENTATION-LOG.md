# P3 Linux Audio POC — Implementation Log

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [记录](#记录)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P3 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | 未指派 |
| 关联任务 | P3.1; P3.2; P3.3; P3.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-AUD-001, TEST-AUD-002, TEST-AUD-003, TEST-AUD-004, TEST-AUD-005, TEST-AUD-006 |
| 相关 Commit | N/A |

## 记录

本阶段进行中。

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-25 | P3-T1 可移植内核骨架 | `native/audio-worker/core/`、`native/audio-worker/tests/`、`native/CMakeLists.txt` | 建立零 PipeWire 内核与设备注入接缝 | 内核可在无 PipeWire 环境构建，6 个用例通过 | `1c22043` |
| 2026-12-25 | P3-T2 控制面 IPC | `native/common/ipc/`、`src/audio/control-client.ts`、`tests/unit/control-client.test.ts` | 复用 TS 帧/握手并加 `SO_PEERCRED`/0700 | C++ 7 用例 + TS 3 用例通过 | `f4d845b` |
| 2026-12-25 | P3-T3 采集数据面 | `native/common/ipc/fd_pass.*`、`native/audio-worker/core/shared_ring.*`、`native/audio-worker/tests/shared_ring_tests.cpp`、`src/audio/frame.ts` | memfd + SCM_RIGHTS + mmap，C++ 跨进程读取；TS 只校验描述符 | C++ 1 用例 + TS 4 用例通过；socket 文件权限按 `docs/04` 取 0600 | `e7593b1` |
| 2026-12-25 | P3-T4 Audio Clock 与游标 | `native/audio-worker/core/audio_clock.*`、`native/audio-worker/tests/clock_tests.cpp` | 单调纳秒 + 采样游标 + 漂移 ppm 打点 | C++ 5 用例通过 | `5a7bb17` |
| 2026-12-25 | P3-T5 TEST-AUD-003/006 E3 | `native/audio-worker/tests/aud_tests.cpp`、`evidence/audio/EV-AUD-003.md`、`evidence/audio/EV-AUD-006.md` | 阻塞/溢出缺口标记 + 有界队列 PSS 预算 | 2 用例 PASS；PSS 增量 4164 KB ≤ 5 MB | `78506e7` |
| 2026-12-25 | P3-T6 Generation 隔离与重连 | `native/audio-worker/core/audio_source.*`、`native/audio-worker/tests/source_tests.cpp`、`evidence/audio/EV-AUD-005.md` | 状态机 + 代次门 + 退避；Fake 10 循环 | 4 用例 PASS；旧代接受 0、恢复 ≤5 s（E3 佐证） | `aaf5d00` |
| 2026-12-25 | P3-T7 播放暂存与显式停止 | `native/audio-worker/core/playback_controller.*`、`native/audio-worker/cli/playback_cli.cpp`、`tests/unit/playback-cli.test.ts` | 2 s 暂存 + `explicit_stop` 幂等 + 停止后拒收 | C++ 3 + TS 3 用例通过；不声称 Physical Silence | `e9e2c1d` |
| 2026-12-25 | P3-T8a PipeWire 设备后端 | `native/audio-worker/core/pipewire_device_backend.{h,cpp}`、`native/audio-worker/cli/pipewire_capture_cli.cpp`、`native/audio-worker/CMakeLists.txt`、`adr/ADR-018-*.md` | 按稳定 `node.name` 绑定 + registry 热插拔主动重连 + 格式协商 + xrun 如实记录 | `DIIS_BUILD_PIPEWIRE_BACKEND=ON` 构建通过；ctest 7/7；物理源 3 s 冒烟 299 帧 gen=1 | 待提交 |
| 2026-12-25 | P3-T8b Profile V 一键验收脚本与证据 Schema | `scripts/acceptance/profile-v-hotplug.sh`、`scripts/acceptance/profile_v_hotplug.py`、`evidence/audio/hotplug-evidence.schema.json` | 路由快照/trap 还原、10 循环销毁重建、无残留断言、独立证据 Schema | 10/10 恢复、最大 0.0223 s ≤5 s、旧代接受 0、残留 0、路由一致 | 待提交 |
| 2026-12-25 | P3-T9 E4 证据采集与回填 | `scripts/acceptance/analyze_e4.py`、`evidence/audio/EV-AUD-001..005.md`、`docs/13` | 30 分钟真实采集 + 热插拔 E4 实测 | 见 `03-TEST-REPORT.md` | 待提交 |
| 2026-12-25 | P3-T10 门禁收尾与状态镜像同步 | `lifecycle/P3/05-PHASE-ACCEPTANCE.md`、`06-NEXT-PHASE-HANDOFF.md`、四份状态镜像 | TEST-AUD-001..006 PASS、Documentation Gate、人工签字 | `validate.py` TOTAL_FAIL 0 | 待提交 |
