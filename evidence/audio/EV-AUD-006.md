# EV-AUD-006 Bounded Queue（E3）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原始结果](#原始结果)

## 范围

沙箱自动化测试（E3）；`docs/11` 不要求设备测试（E4）。生产者以 3 倍容量速度写入 512 帧采集环，断言队列长度不超过容量，且进程 PSS 增量不超过 5 MB。PSS 取自 `/proc/self/smaps_rollup`。环境见 [EV-ENV-001](../environment/EV-ENV-001.md)。

## 原始结果

```text
$ ./build/native/audio-worker/diis_aud_tests
TEST-AUD-003 blocked=300 frames dropped=292 retained=8
PASS aud003_every_gap_is_marked
TEST-AUD-006 capacity=512 dropped=1024 pss_delta_kb=4164 (limit 5120)
PASS aud006_bounded_queue_and_pss_budget
2 cases, 0 failed
```

结论：TEST-AUD-006 **PASS（E3）**。队列有界（512 帧），PSS 增量 4164 KB ≤ 5 MB。
