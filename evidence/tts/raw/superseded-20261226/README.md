# Superseded E4 raw evidence (2026-12-26 fix round)

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../../../docs/00-DOCUMENT-INDEX.md)

**目录**：[说明](#说明)

## 说明

Contents of this directory are the ORIGINAL P5-V8 (TEST-TTS-001) and P5-V10
(TEST-TTS-007) raw artifacts, preserved byte-for-byte after the review fix
round re-ran both cases in place:

- `p5-v8-e4-001/` — superseded by the E4-001 rerun that adds the docs/21
  §报告口径 table-2 columns (P1-8: `service_first_chunk_ms`, online RTF,
  service PSS peak / RSS HWM via /proc sampling, sampling span+count).
  Same frozen threshold (`threshold-freeze.json`, p95 ≤ 1000 ms, unchanged).
- `p5-v10-e4/` — superseded by the E4-007 rerun under the corrected overlap
  metric (P0-1): the harness output ledger is now booked at the device
  write-out instant (`wts_ns` + write-cursor sample ranges), so
  `overlap_samples` is no longer guaranteed by the submit-side cursor.

Current evidence lives one level up (`../p5-v8-e4/`, `../p5-v10-e4/`); the
EV-TTS-003 / EV-TTS-007 write-ups describe the old vs new methodology and the
new numbers. Nothing here was deleted; nothing here feeds the current matrix
numbers.
