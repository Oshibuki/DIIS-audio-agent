# EV-AUD-002 Sample Cursor 单调（E4）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原始结果](#原始结果) · [结论](#结论)

## 范围

目标机 E4 本机实测，复用 [EV-AUD-001](EV-AUD-001.md) 的 30 分钟连续采集日志 `raw/EV-AUD-001-002.jsonl`，逐帧检查 `start_sample`/`end_sample` 单调连续、缺口均带 `discontinuity` 标记。判据（`docs/11`）：单调性/连续性违例=0。指标见 `raw/EV-AUD-001-002-metrics.json`。

## 原始结果

复用 [EV-AUD-001](EV-AUD-001.md) 的 `raw/EV-AUD-001-002.jsonl`，逐帧检查 `start_sample`/`end_sample`：

```text
$ .venv/bin/python scripts/acceptance/analyze_e4.py --mode capture ...
{
  "frames": 180503,
  "cursor_violations": 0,
  "unmarked_gaps": 0,
  "discontinuity_frames": 1
}
```

180503 帧 `start_sample` 逐帧 +480 单调递增、`end_sample = start_sample + 480`；唯一标记为首帧初始建流，无未标记缺口；`cursor_violations=0`。

## 结论

TEST-AUD-002 **PASS（E4）**：Sample Cursor 单调连续，违例=0。
