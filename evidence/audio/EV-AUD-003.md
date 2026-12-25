# EV-AUD-003 Discontinuity（E3）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原始结果](#原始结果)

## 范围

沙箱自动化测试（E3）；`docs/11` 不要求设备测试（E4）。消费者阻塞 3 s 的 10 ms 帧（300 帧），环形容量 8 帧，溢出丢最旧；断言恢复后首帧 `discontinuity=true`，第二次溢出再次标记。环境见 [EV-ENV-001](../environment/EV-ENV-001.md)。

## 原始结果

```text
$ ./build/native/audio-worker/diis_aud_tests
TEST-AUD-003 blocked=300 frames dropped=292 retained=8
PASS aud003_every_gap_is_marked
TEST-AUD-006 capacity=512 dropped=1024 pss_delta_kb=4164 (limit 5120)
PASS aud006_bounded_queue_and_pss_budget
2 cases, 0 failed
```

结论：TEST-AUD-003 **PASS（E3）**。缺口在恢复后的首帧与第二次溢出后均被标记。
