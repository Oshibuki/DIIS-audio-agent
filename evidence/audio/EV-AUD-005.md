# EV-AUD-005 Generation 递增（E3 佐证 + E4 目标机）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [E3 原始结果](#e3-原始结果) · [E4 原始结果](#e4-原始结果) · [结论](#结论)

## 范围

E3 沙箱用 `FakeDeviceBackend` 风格虚拟时钟验证状态机与代次隔离：10 循环「消失 → 缺席 2 s → 重现」，断言 `generation` 每次 +1、旧代帧接受数 = 0、单次恢复 ≤ 5 s、无崩溃。环境见 [EV-ENV-001](../environment/EV-ENV-001.md)。E4 目标机补录复用 [EV-AUD-004](EV-AUD-004.md) 的 Profile V 10 循环虚拟节点销毁/重建，验证真实 PipeWire 后端每次重连进入 `STREAMING` 时 `generation` 单调递增（1→11）、旧代帧清空且旧代接受数=0。指标见 `raw/EV-AUD-005-metrics.json`。

## E3 原始结果

```text
$ ./build/native/audio-worker/diis_source_tests
PASS source_state_machine_follows_documented_transitions
PASS source_rejects_old_generation_frames
PASS source_recovers_from_ten_cycles_within_five_seconds
PASS source_backoff_exhausts_into_failed
4 cases, 0 failed
```

## E4 原始结果

```text
$ .venv/bin/python scripts/acceptance/analyze_e4.py --mode hotplug --input evidence/audio/raw/EV-AUD-004-profile-v.jsonl --output evidence/audio/raw/EV-AUD-005-metrics.json
{
  "generations": [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11],
  "generation_count": 11,
  "strictly_increasing": true,
  "old_generation_accepted": 0,
  "gen_first_t": {"1": 0.0165819, "2": 3.7343, "3": 6.96997, "4": 10.2057,
                  "5": 13.4399, "6": 16.6855, "7": 19.9138, "8": 23.1494,
                  "9": 26.3918, "10": 29.6315, "11": 32.8578}
}
```

## 结论

TEST-AUD-005 **PASS（E4 本机，Profile V per ADR-017）**：每次设备切换 generation 递增且旧帧拒绝=0。物理 USB 设备切换（Profile U）未覆盖，随 EV-AUD-004 一并披露。
