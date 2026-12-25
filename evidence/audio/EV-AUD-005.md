# EV-AUD-005 Generation 递增（E3 佐证）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原始结果](#原始结果)

## 范围

**E3 佐证，不替代 E4**。`docs/11` 的 TEST-AUD-005 要求目标设备切换与格式变化（E4）；本记录只用 `FakeDeviceBackend` 风格的虚拟时钟验证状态机与代次隔离：10 循环「消失 → 缺席 2 s → 重现」，断言 `generation` 每次 +1、旧代帧接受数 = 0、单次恢复 ≤ 5 s、无崩溃。环境见 [EV-ENV-001](../environment/EV-ENV-001.md)。

## 原始结果

```text
$ ./build/native/audio-worker/diis_source_tests
PASS source_state_machine_follows_documented_transitions
PASS source_rejects_old_generation_frames
PASS source_recovers_from_ten_cycles_within_five_seconds
PASS source_backoff_exhausts_into_failed
4 cases, 0 failed
```

结论：代次隔离与重连状态机 **E3 佐证通过**；TEST-AUD-005 的 E4 设备切换仍待目标机。
