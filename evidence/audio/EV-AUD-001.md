# EV-AUD-001 连续采集 30 分钟（E4）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原始结果](#原始结果) · [结论](#结论)

## 范围

目标机 E4 本机实测（Deepin 25 / PipeWire 1.6.4），绑定物理 HDA 源 `alsa_input.pci-0000_03_00.6.analog-stereo`（SN6140 Analog，Source 61），通过 `diis_pipewire_capture_cli --seconds 1805` 连续采集 ≥30 分钟。判据（`docs/11`）：未标记缺口=0，xrun 如实记录。逐帧描述符见 `raw/EV-AUD-001-002.jsonl`（24 MB，目标机本地留存、不入 git，同 `*.wav`/`*.pcm` 原始大文件口径），指标见 `raw/EV-AUD-001-002-metrics.json` 与 `raw/EV-AUD-001-002.stdout.txt`（入 git）；原始 PCM 不出进程、不入 git。

## 原始结果

```text
$ ./build/native/audio-worker/diis_pipewire_capture_cli --node alsa_input.pci-0000_03_00.6.analog-stereo --seconds 1805 --report evidence/audio/raw/EV-AUD-001-002.jsonl --profile V_virtual_pipewire
{"seconds":"1805.001","frames":180503,"discontinuities":1,"gen":1,"xrun":0,"reconnect":0,"dropped":0}
CAPTURE_DONE exit=0

$ .venv/bin/python scripts/acceptance/analyze_e4.py --mode capture --input evidence/audio/raw/EV-AUD-001-002.jsonl --output evidence/audio/raw/EV-AUD-001-002-metrics.json
{
  "seconds": 1805.0,
  "frames": 180503,
  "xrun": 0,
  "dropped": 0,
  "discontinuity_frames": 1,
  "unmarked_gaps": 0,
  "cursor_violations": 0,
  "old_generation_accepted": 0,
  "first_t": "0.0123761",
  "last_t": "1805",
  "sample_rate": 48000,
  "frame_samples": 480,
  "expect_30min": true
}
```

连续采集 1805 s（≥30 min），180503 帧（10 ms/帧、48 kHz/2ch/S16LE）。唯一 `discontinuity=true` 为首帧（初始建流），全程 `unmarked_gaps=0`、`xrun=0`、`dropped=0`、`reconnect=0`。xrun 如实记录为 0，未美化。

## 结论

TEST-AUD-001 **PASS（E4）**：连续采集 ≥30 分钟，未标记缺口=0，xrun 如实记录=0。
