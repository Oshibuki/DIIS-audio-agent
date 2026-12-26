#!/usr/bin/env python3
"""P5-V8 (issue #63) E4 statistics + verdict for TEST-TTS-001 / TEST-TTS-006.

Reads the raw driver JSON written by scripts/acceptance/tts-e4-driver.ts and
the harness stats files next to it, computes the frozen acceptance numbers and
writes a verdict JSON. Honest FAIL on any unmet criterion (thresholds were
frozen before scoring; never widened here).

TEST-TTS-001: first_audio_ms = TS client speak() -> first non-empty
  TtsEvent.audio (docs/21 §指标定义); p50/p95 over N>=20 samples; PASS iff
  p95 <= threshold from the pre-run freeze record (DEC-P5-005).

TEST-TTS-006: per-rate duration error vs the same-text 16k baseline <=1%;
  negotiated-format compliance; playback-chain sanity (dropped=0 etc.);
  no-speed-change content evidence (envelope correlation + optional reference
  ASR through the accepted P4 chain; CER is relative reference only, docs/21
  §原则 3); listening check recorded as manual-review slot (user volume ~2%).

Usage:
  tts-e4-stats.py --test 001 --driver-json F --out F [--freeze-json F] [--driver-rc N]
  tts-e4-stats.py --test 006 --driver-json F --out F [--text-id ID] [--driver-rc N]
"""
import argparse
import array
import importlib.util
import json
import math
import shutil
import statistics
import subprocess
import sys
import wave
from datetime import datetime
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]


def percentile(xs: list[float], q: float) -> float:
    """Linear-interpolation percentile (numpy default method), documented in output."""
    s = sorted(xs)
    if not s:
        raise ValueError("empty sample")
    k = (len(s) - 1) * q / 100.0
    f = math.floor(k)
    c = min(f + 1, len(s) - 1)
    return s[f] + (s[c] - s[f]) * (k - f)


def load_json(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def pcm_path(driver_json: Path, name: str) -> Path:
    return driver_json.parent / name


def read_pcm_samples(path: Path) -> array.array:
    a = array.array("h")
    a.frombytes(path.read_bytes())
    return a


def pcm_metrics(samples: array.array, rate: int) -> dict:
    if not samples:
        return {"samples": 0}
    peak = max(max(samples), -min(samples))
    clipped = sum(1 for s in samples if s >= 32760 or s <= -32767)
    # longest zero run (dead-air / gating artifact proxy) in ms
    run = best = 0
    for s in samples:
        run = run + 1 if s == 0 else 0
        best = max(best, run)
    rms = math.sqrt(sum(s * s for s in samples) / len(samples))
    return {
        "samples": len(samples),
        "peak_abs": peak,
        "clipped_samples": clipped,
        "rms": round(rms, 1),
        "rms_full_scale": round(rms / 32767.0, 4),
        "longest_zero_run_ms": round(best * 1000.0 / rate, 1),
    }


def write_wav(samples: array.array, rate: int, path: Path) -> None:
    import struct

    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(struct.pack(f"<{len(samples)}h", *samples))


def ffmpeg_to_16k(src: Path, dst: Path) -> bool:
    ff = shutil.which("ffmpeg")
    if not ff:
        return False
    subprocess.run(
        [ff, "-hide_banner", "-loglevel", "error", "-y", "-i", str(src),
         "-ac", "1", "-ar", "16000", "-c:a", "pcm_s16le", str(dst)],
        check=True, timeout=120,
    )
    return True


def resample_linear(src: array.array, dst_rate: int, src_rate: int) -> array.array:
    """Envelope-probe only linear resample (never used for timing metrics)."""
    n = int(len(src) * dst_rate / src_rate)
    out = array.array("h", [0]) * n
    for j in range(n):
        pos = j * src_rate / dst_rate
        i = int(pos)
        frac = pos - i
        a = src[i]
        b = src[i + 1] if i + 1 < len(src) else a
        out[j] = int(a + (b - a) * frac)
    return out


def envelope(samples: array.array, block_ms: float = 50.0) -> list[float]:
    n = max(1, int(16.0 * block_ms))
    out = []
    for i in range(0, len(samples), n):
        blk = samples[i:i + n]
        if not blk:
            continue
        out.append(math.sqrt(sum(s * s for s in blk) / len(blk)))
    return out


def pearson(a: list[float], b: list[float]) -> float:
    n = min(len(a), len(b))
    a, b = a[:n], b[:n]
    if n < 4:
        return float("nan")
    ma, mb = statistics.fmean(a), statistics.fmean(b)
    va = sum((x - ma) ** 2 for x in a)
    vb = sum((x - mb) ** 2 for x in b)
    if va == 0 or vb == 0:
        return float("nan")
    cov = sum((x - ma) * (y - mb) for x, y in zip(a, b))
    return cov / math.sqrt(va * vb)


def best_lag_corr(base: list[float], other: list[float], max_blocks: int = 8) -> tuple[float, int]:
    best = (pearson(base, other), 0)
    for lag in range(-max_blocks, max_blocks + 1):
        if lag == 0:
            continue
        if lag > 0:
            a, b = base[lag:], other
        else:
            a, b = base, other[-lag:]
        r = pearson(a, b)
        if not math.isnan(r) and r > best[0]:
            best = (r, lag)
    return best


def expected_upsampled(n16: int, rate: int) -> int:
    """ceil(N16 * L/M) for reduced integer ratio rate/16000 (contract formula)."""
    from math import gcd

    g = gcd(rate, 16000)
    L, M = rate // g, 16000 // g
    return -(-n16 * L // M)


# ---------------- TEST-TTS-001 ----------------

def stats_001(args) -> int:
    dj = Path(args.driver_json)
    d = load_json(dj)
    samples = [s["first_audio_ms"] for s in d["samples"] if s.get("first_audio_ms") is not None]
    # docs/21 §报告口径 table-2 columns (P1-8): service_first_chunk_ms + online
    # RTF come from the driver's derived per-segment fields; PSS peak / RSS HWM
    # / sampling span+count from the driver's /proc sampler block.
    svc_first = [
        s["service_first_chunk_ms"] for s in d["samples"]
        if s.get("service_first_chunk_ms") is not None
    ]
    rtfs = [s["rtf_online"] for s in d["samples"] if s.get("rtf_online") is not None]
    mem = d.get("memory_sampling") or {}
    freeze = None
    freeze_path = Path(args.freeze_json) if args.freeze_json else None
    if freeze_path and freeze_path.is_file():
        freeze = load_json(freeze_path)
    threshold_ms = float(freeze["p95_first_audio_ms_max"]) if freeze else 1000.0
    p50 = percentile(samples, 50) if samples else float("nan")
    p95 = percentile(samples, 95) if samples else float("nan")
    hs = d.get("playback", {}).get("harness_stats", {})
    checks = {
        "sample_count>=20": len(samples) >= 20,
        "all_samples_complete": d.get("incomplete", 1) == 0 and len(samples) == len(d["samples"]),
        "zero_error_events": d.get("error_events") == 0 and d.get("speak_failures") == 0,
        "p95<=frozen_threshold": bool(samples) and p95 <= threshold_ms,
        "freeze_recorded_before_run": bool(
            freeze and freeze.get("frozen_at") and d.get("run_started_at")
            and datetime.fromisoformat(freeze["frozen_at"]) <= datetime.fromisoformat(d["run_started_at"])
        ),
        "threshold_not_widened": bool(freeze) and freeze.get("p95_first_audio_ms_max") == freeze.get("proposed_p95_first_audio_ms_max"),
        "client_ring_dropped==0": d.get("ring_dropped") == 0,
        "harness_ring_dropped==0": hs.get("ring_dropped") == 0,
        "harness_peak_staged<=200": hs.get("peak_staged_frames", 999) <= 200,
        "harness_frontier_violations==0": hs.get("frontier_violations") == 0,
        "harness_clean_exit": str(d.get("playback", {}).get("harness_exit", "")).startswith("exited:0"),
        "driver_rc==0": int(args.driver_rc or 0) == 0,
        "docs21_required_columns_present": (
            len(svc_first) == len(samples)
            and len(rtfs) == len(samples)
            and int(mem.get("sample_count") or 0) > 0
            and float(mem.get("sample_span_s") or 0) > 0
            and bool(mem.get("pss_peak_kb", {}).get("service"))
            and bool(mem.get("rss_hwm_kb", {}).get("service"))
        ),
    }
    verdict = "PASS" if all(checks.values()) else "FAIL"
    out = {
        "test_id": "TEST-TTS-001",
        "env_level": "E4",
        "metric": "first_audio_ms (speak call -> first non-empty TtsEvent.audio, real client) "
                  "+ docs/21 table-2 companion columns (P1-8)",
        "percentile_method": "linear interpolation on sorted samples (numpy default)",
        "n": len(samples),
        "p50_ms": round(p50, 2),
        "p95_ms": round(p95, 2),
        "voice_id": d.get("voice_id"),
        "subset": d.get("corpus", {}).get("subset"),
        "min_ms": round(min(samples), 2) if samples else None,
        "max_ms": round(max(samples), 2) if samples else None,
        "sorted_ms": samples and [round(x, 2) for x in sorted(samples)] or [],
        "service_first_chunk_ms": {
            "definition": "first_audio_ms − tts.speak→tts.speak_accepted RTT (client-side decomposition "
                          "of the docs/21 service-side span; excludes control-plane RT, includes ring→client "
                          "delivery ≈ sub-ms; auxiliary diagnostic, not the 001 gate)",
            "n": len(svc_first),
            "p50": round(percentile(svc_first, 50), 2) if svc_first else None,
            "p95": round(percentile(svc_first, 95), 2) if svc_first else None,
        },
        "rtf_online": {
            "definition": "synth_span / audio_duration; synth_span = segment_done − speak − accepted RTT "
                          "(docs/21 在线 RTF, rtf_mode=online_synth, no artificial playback wait)",
            "n": len(rtfs),
            "mean": round(sum(rtfs) / len(rtfs), 4) if rtfs else None,
            "p50": round(percentile(rtfs, 50), 4) if rtfs else None,
            "p95": round(percentile(rtfs, 95), 4) if rtfs else None,
        },
        "memory_sampling": mem,
        "threshold": {
            "p95_max_ms": threshold_ms,
            "status": "Frozen (Proposed->生效 pre-run)" if freeze else "unfrozen",
            "freeze_file": freeze_path.name if freeze_path and freeze_path.is_file() else None,
            "freeze": freeze,
        },
        "checks": checks,
        "failed_checks": [k for k, v in checks.items() if not v],
        "verdict": verdict,
        "run_started_at": d.get("run_started_at"),
        "computed_at": datetime.now().astimezone().isoformat(timespec="seconds"),
        "notes": "E4 全链真引擎（LtVox pinned upstream + 真 src/tts 客户端 + harness 实播物理默认 Sink）；"
                 "沙箱/E3/Fake 数字未混入。docs/21 首包与性能表列全（P1-8 补跑轮）：first_audio_ms、"
                 "service_first_chunk_ms、在线 RTF、服务进程 PSS 峰值/RSS HWM（/proc/smaps_rollup 周期采样）"
                 "与采样时长/条数。",
    }
    Path(args.out).write_text(json.dumps(out, ensure_ascii=False, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(f"TEST-TTS-001: n={out['n']} p50={out['p50_ms']}ms p95={out['p95_ms']}ms "
          f"threshold<={threshold_ms}ms "
          f"svc_first_p95={out['service_first_chunk_ms']['p95']}ms "
          f"rtf_p95={out['rtf_online']['p95']} "
          f"pss_peak={mem.get('pss_peak_kb', {}).get('service')}kB "
          f"-> {verdict}")
    return 0 if verdict == "PASS" else 1


# ---------------- TEST-TTS-002 (issue #64) ----------------

def stats_002(args) -> int:
    d = load_json(Path(args.driver_json))
    phases = d.get("phases", [])
    checks: dict[str, bool] = {}
    table = []
    for p in phases:
        name = p["phase"]
        hs = p.get("harness_stats", {})
        fast = name.startswith("fast")
        checks[f"{name}: ring_dropped==0"] = hs.get("ring_dropped") == 0
        checks[f"{name}: peak_staged<=200"] = hs.get("peak_staged_frames", 10**9) <= 200
        checks[f"{name}: frontier_violations==0"] = hs.get("frontier_violations") == 0
        checks[f"{name}: clean_exit"] = str(p.get("harness_exit", "")).startswith("exited:0")
        checks[f"{name}: zero_error_events"] = (
            p.get("error_events") == 0 and p.get("speak_failures", 0) == 0
        )
        checks[f"{name}: all_segment_done"] = p.get("segments_missing_done", 10**9) == 0
        checks[f"{name}: client_ring_dropped==0"] = p.get("ring_dropped") == 0
        if fast:
            # DEC-P5-004: underrun==0 hardline applies to fast synthesis only.
            checks[f"{name}: underrun==0"] = hs.get("underrun_frames") == 0
        else:
            sup = p.get("supply", {})
            # Injection validity: a nonzero supply really ran below 1x realtime.
            supplied = sup.get("supplied_audio_s", 0)
            checks[f"{name}: supply_below_realtime"] = (
                supplied > 0 and sup.get("supply_span_s", 0) >= 1.7 * supplied
            )
        table.append(
            {
                "phase": name,
                "kind": "fast" if fast else "slow (paced, underrun recorded, no zero gate)",
                "chunks": hs.get("chunks"),
                "output_frames": hs.get("output_frames"),
                "peak_staged_frames": hs.get("peak_staged_frames"),
                "ring_dropped": hs.get("ring_dropped"),
                "underrun_frames": hs.get("underrun_frames"),
                "startup_zero_frames": hs.get("startup_zero_frames"),
                "tail_zero_frames": hs.get("tail_zero_frames"),
                "backpressure_events": hs.get("backpressure_events"),
                "submit_retries": hs.get("submit_retries"),
                "submitted_samples": hs.get("submitted_samples"),
                "output_samples": hs.get("output_samples"),
                "frontier_violations": hs.get("frontier_violations"),
                "supply": p.get("supply"),
                "harness_exit": p.get("harness_exit"),
            }
        )
    checks["driver_rc==0"] = int(args.driver_rc or 0) == 0
    verdict = "PASS" if all(checks.values()) else "FAIL"
    out = {
        "test_id": "TEST-TTS-002",
        "env_level": "E4",
        "metric": "staging waterline peak (frames) / ring dropped / underrun, real LtVox + harness live playback",
        "criteria": "peak_staged_frames<=200 (2.0 s logical waterline) and ring_dropped==0 in every phase; "
                    "underrun_frames==0 gated on fast phases only; slow phase underrun recorded per DEC-P5-004",
        "phases": table,
        "checks": checks,
        "failed_checks": [k for k, v in checks.items() if not v],
        "verdict": verdict,
        "run_started_at": d.get("run_started_at"),
        "computed_at": datetime.now().astimezone().isoformat(timespec="seconds"),
        "notes": "快合成（自然速度 + 多段连发）欠载=0 为硬线；慢合成（受控 0.5x pace 注入）欠载如实记录、"
                 "不设零判（DEC-P5-004 修订口径）。E3/Fake 数字未混入。",
    }
    Path(args.out).write_text(json.dumps(out, ensure_ascii=False, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    fast_rows = [r for r in table if r["kind"] == "fast"]
    slow_rows = [r for r in table if r["kind"] != "fast"]
    print(
        "TEST-TTS-002: "
        + " ".join(f"fast[{r['phase']}]=peak{r['peak_staged_frames']}/drop{r['ring_dropped']}/und{r['underrun_frames']}" for r in fast_rows)
        + " | "
        + " ".join(f"slow[{r['phase']}]=peak{r['peak_staged_frames']}/drop{r['ring_dropped']}/und{r['underrun_frames']} (recorded)" for r in slow_rows)
        + f" -> {verdict}"
    )
    return 0 if verdict == "PASS" else 1


# ---------------- TEST-TTS-004 (issue #64) ----------------

def stats_004(args) -> int:
    dj = Path(args.driver_json)
    d = load_json(dj)
    hs = d.get("harness_stats", {})
    rows = []
    log_path = dj.parent / d.get("frontier_log", "")
    if d.get("frontier_log") and log_path.is_file():
        rows = [json.loads(l) for l in log_path.read_text(encoding="utf-8").splitlines() if l.strip()]
    led = []
    if d.get("ledger_file") and (dj.parent / d["ledger_file"]).is_file():
        led = [json.loads(l) for l in (dj.parent / d["ledger_file"]).read_text(encoding="utf-8").splitlines() if l.strip()]

    violations = 0
    violation_reasons = []
    prev = None
    for i, r in enumerate(rows):
        sub, con = r["submitted_samples"], r["consumed_samples"]
        if con > sub:
            violations += 1
            violation_reasons.append(f"row {i}: consumed {con} > submitted {sub}")
        if prev is not None and (sub < prev[0] or con < prev[1]):
            violations += 1
            violation_reasons.append(f"row {i}: frontier regression {prev} -> {(sub, con)}")
        prev = (sub, con)

    ledger_gaps = 0
    last_end = None
    for e in led:
        if last_end is not None and e["start"] != last_end:
            ledger_gaps += 1
        last_end = e["end"]
    ledger_total = sum(e["end"] - e["start"] for e in led)
    staged_boundary = hs.get("submitted_samples", -1)
    checks = {
        "harness_native_violations==0": hs.get("frontier_violations") == 0,
        "log_recheck_violations==0": violations == 0,
        "continuous_sampling": len(rows) >= 200 and len(rows) == hs.get("frontier_samples"),
        "consumed_never_exceeds_submitted": bool(rows) and max(r["consumed_samples"] for r in rows) <= max(r["submitted_samples"] for r in rows),
        "ledger_within_staged_boundary": bool(led) and (last_end or 0) <= staged_boundary,
        "ledger_contiguous": ledger_gaps == 0,
        "ledger_total==consumed_samples": ledger_total == hs.get("output_samples"),
        "ring_dropped==0": hs.get("ring_dropped") == 0,
        "staged_boundary==submitted_samples": staged_boundary == hs.get("submitted_samples"),
        "zero_error_events": d.get("error_events") == 0,
        "clean_exit": str(d.get("harness_exit", "")).startswith("exited:0"),
        "client_ring_dropped==0": d.get("ring_dropped") == 0,
        "driver_rc==0": int(args.driver_rc or 0) == 0,
    }
    verdict = "PASS" if all(checks.values()) else "FAIL"
    span = (rows[-1]["t_ms"] - rows[0]["t_ms"]) / 1000 if len(rows) >= 2 else 0
    out = {
        "test_id": "TEST-TTS-004",
        "env_level": "E4",
        "metric": "submitted/consumed frontier continuous sampling (native harness FrontierMonitor seam, ~5 ms cadence)",
        "criteria": "consumed<=submitted, both monotonically non-decreasing, emitted ledger never crosses the staged "
                    "(submitted) boundary; violations==0 (docs/21 §Submitted Frontier)",
        "samples": len(rows),
        "sample_span_s": round(span, 3),
        "sample_cadence_ms": round(span * 1000 / (len(rows) - 1), 3) if len(rows) >= 2 else None,
        "harness_frontier_samples": hs.get("frontier_samples"),
        "harness_frontier_violations": hs.get("frontier_violations"),
        "recheck_violations": violations,
        "violation_reasons": violation_reasons[:20],
        "final_frontiers": {
            "submitted_samples": hs.get("submitted_samples"),
            "consumed_samples": hs.get("output_samples"),
        },
        "ledger_rows": len(led),
        "ledger_last_end_sample": last_end,
        "ledger_contiguous": ledger_gaps == 0,
        "ledger_discarded_stale_frames": hs.get("discarded_stale_frames"),
        "checks": checks,
        "failed_checks": [k for k, v in checks.items() if not v],
        "verdict": verdict,
        "run_started_at": d.get("run_started_at"),
        "computed_at": datetime.now().astimezone().isoformat(timespec="seconds"),
        "notes": "前沿采样来自 native 播放驱动统计接缝（FrontierMonitor.sample 每 ~5 ms，--frontier-log JSONL 全量落盘），"
                 "非人工估算；verdict 另对逐帧输出账本与已 stage 边界做机器复核。E3/Fake 数字未混入。",
    }
    Path(args.out).write_text(json.dumps(out, ensure_ascii=False, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(
        f"TEST-TTS-004: samples={len(rows)} cadence={out['sample_cadence_ms']}ms "
        f"native_viol={hs.get('frontier_violations')} recheck_viol={violations} -> {verdict}"
    )
    return 0 if verdict == "PASS" else 1


# ---------------- TEST-TTS-006 ----------------

def asr_chain_hint() -> Path | None:
    for cand in (
        Path(os_env("DIIS_ASR_BUILD_DIR") or ""),
        REPO_ROOT / "build" / "native-sherpa",
    ):
        if cand and (cand / "services" / "asr" / "diis-asr-service").is_file():
            return cand
    hits = sorted(Path.home().glob("*/DIIS-audio-agent/build/native-sherpa"))
    for h in hits:
        if (h / "services" / "asr" / "diis-asr-service").is_file():
            return h
    return None


def os_env(key: str) -> str:
    import os

    return os.environ.get(key, "")


def load_cer_module():
    p = REPO_ROOT / "scripts" / "acceptance" / "tts-eval-cer.py"
    spec = importlib.util.spec_from_file_location("tts_eval_cer", p)
    mod = importlib.util.module_from_spec(spec)
    sys.modules["tts_eval_cer"] = mod
    spec.loader.exec_module(mod)
    return mod


def asr_content_check(driver_json: Path, out: Path, text: str, wavs: dict[str, Path]) -> dict:
    """Reference ASR pass over 16k-baseline / 24k->16k / 48k->16k (relative
    reference only, docs/21 §原则3). Degrades to skipped with reason."""
    build = asr_chain_hint()
    if build is None:
        return {"skipped": "diis-asr-service (sherpa) build not found; set DIIS_ASR_BUILD_DIR"}
    try:
        cer_mod = load_cer_module()
        model_dir = cer_mod.asr_model_dir()
    except SystemExit as e:
        return {"skipped": f"ASR model dir: {e}"}
    import asr_metrics

    # ASR intermediates stay out of evidence/ (validate scans evidence for
    # literal paths; logs carry them). Only the summarized result goes to the
    # verdict JSON; raw transcripts land in the events file here.
    work = REPO_ROOT / "build" / "tts-e4-asr006"
    work.mkdir(parents=True, exist_ok=True)
    wav_root = work / "wav16k"
    wav_root.mkdir(parents=True, exist_ok=True)
    items = []
    for label, src in wavs.items():
        dst = wav_root / f"{label}.wav"
        if label == "baseline16k":
            shutil.copyfile(src, dst)
        elif not ffmpeg_to_16k(src, dst):
            return {"skipped": "ffmpeg missing for 24k/48k -> 16k unify"}
        items.append({"id": label, "audio_ref": f"{label}.wav", "ref_text": text, "status": "ok"})
    mf = work / "manifest.json"
    mf.write_text(json.dumps({"subset": "zh-base", "synthetic": True,
                              "source": {"name": "p5-v8 e4-006 content", "license": "n/a",
                                         "retrieved_at": datetime.now().strftime("%Y-%m-%d")},
                              "items": items}, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    clips = cer_mod.run_harness(
        build / "services" / "asr" / "diis-asr-service",
        build / "services" / "asr" / "diis-asr-harness",
        work, model_dir, wav_root, mf,
        work / "events.jsonl", work / "harness.log", 2,
    )
    transcripts = {c["id"]: c.get("final_text", "") for c in clips}
    (out.parent / "EV-TTS-004-transcripts.json").write_text(
        json.dumps(transcripts, ensure_ascii=False, indent=2, sort_keys=True) + "\n",
        encoding="utf-8")
    by_id = {c["id"]: c for c in clips}
    res = {}
    for label in wavs:
        hyp = (by_id.get(label) or {}).get("final_text", "")
        score = asr_metrics.cer(text, hyp, digits="keep")
        res[label] = {"hyp": hyp, "cer": round(score.rate, 4)}
    return {"chain": "diis-asr-service --engine sherpa + harness offline (P4 accepted)",
            "model": "bilingual-zh-en-int8", "build_masked": str(build).replace(str(Path.home()), "<HOME>"),
            "disclaimer": "CER 仅作可懂度参考（裁判 ASR 误差底噪），不作音质 PASS/FAIL（docs/21 §原则3）",
            "results": res}


def stats_006(args) -> int:
    dj = Path(args.driver_json)
    d = load_json(dj)
    out = Path(args.out)
    phases = {p["label"]: p for p in d["phases"]}
    need = ["16k-run1", "24k", "48k", "16k-repeat"]
    missing = [k for k in need if k not in phases]
    checks: dict[str, bool] = {"all_phases_present": not missing, "driver_rc==0": int(args.driver_rc or 0) == 0}
    base = phases.get("16k-run1") or {}
    n16 = int(base.get("pcm_samples", 0))
    dur16 = n16 / 16000.0
    det = {
        "same_sample_count": bool(base) and base.get("pcm_samples") == phases.get("16k-repeat", {}).get("pcm_samples"),
        "same_sha256": bool(base) and base.get("pcm_sha256") == phases.get("16k-repeat", {}).get("pcm_sha256"),
    }
    rates = {}
    content = {}
    base_pcm = None
    if n16:
        base_pcm = read_pcm_samples(pcm_path(dj, base["pcm_file"]))
    for label, rate in (("24k", 24000), ("48k", 48000)):
        p = phases.get(label)
        if not p:
            continue
        n = int(p["pcm_samples"])
        dur = n / rate
        err_pct = abs(dur - dur16) / dur16 * 100 if dur16 else float("nan")
        exp = expected_upsampled(n16, rate) if n16 else None
        hs = p.get("harness_stats", {})
        checks[f"{label}_duration_err<=1%"] = bool(n) and err_pct <= 1.0
        checks[f"{label}_negotiated_format_ok"] = p.get("negotiated_format_violations") == 0 and p.get("error_events") == 0
        checks[f"{label}_segment_done"] = bool(p.get("segment_done"))
        checks[f"{label}_playback_dropped==0"] = hs.get("ring_dropped") == 0 and hs.get("frontier_violations") == 0
        checks[f"{label}_playback_output>0"] = hs.get("output_frames", 0) > 0
        checks[f"{label}_harness_clean_exit"] = str(p.get("harness_exit", "")).startswith("exited:0")
        rates[label] = {
            "rate": rate,
            "pcm_samples": n,
            "duration_s": round(dur, 4),
            "baseline_16k_samples": n16,
            "baseline_duration_s": round(dur16, 4),
            "duration_error_pct": round(err_pct, 4),
            "expected_samples_formula_ceil_N16L_over_M": exp,
            "formula_exact": exp == n,
            "first_audio_ms": p.get("first_audio_ms"),
            "audio_chunks": p.get("audio_chunks"),
            "harness": {"output_frames": hs.get("output_frames"),
                        "ring_dropped": hs.get("ring_dropped"),
                        "peak_staged_frames": hs.get("peak_staged_frames"),
                        "frontier_violations": hs.get("frontier_violations"),
                        "underrun_frames": hs.get("underrun_frames"),
                        "target_node": hs.get("target_node"),
                        "exit": p.get("harness_exit")},
        }
        p_pcm = read_pcm_samples(pcm_path(dj, p["pcm_file"]))
        content[label] = {"pcm": pcm_metrics(p_pcm, rate)}
        # no-speed-change: envelope of the rate-correct resample back to 16k
        if base_pcm:
            # 48k: exact every-3rd-sample tap (bit-level structure probe);
            # 24k: linear resample back to 16k (envelope-only).
            back = p_pcm[::3] if rate == 48000 else resample_linear(p_pcm, 16000, rate)
            env_b, env_o = envelope(base_pcm), envelope(back)
            r, lag = best_lag_corr(env_b, env_o)
            content[label]["envelope_vs_16k_baseline"] = {
                "pearson_r": round(r, 4), "best_lag_blocks_50ms": lag,
                "duration_ratio_back_to_16k": round(len(back) / n16, 4),
            }
        wav = out.parent / f"{p['pcm_file'][:-4]}.wav" if p["pcm_file"].endswith(".pcm") else Path(str(p["pcm_file"]) + ".wav")
        write_wav(p_pcm, rate, wav)
        rates[label]["wav_file"] = wav.name
    base["wav_note"] = "baseline WAV written for ASR unify" if base else None
    if base and n16:
        basewav = out.parent / "e4-006-16k-run1.wav"
        write_wav(base_pcm, 16000, basewav)
    checks["engine_determinism_same_samples"] = det["same_sample_count"]
    # intelligibility via reference ASR over the three renders
    wavs = {}
    if base and n16:
        wavs["baseline16k"] = out.parent / "e4-006-16k-run1.wav"
    for label, p in (("24k", phases.get("24k")), ("48k", phases.get("48k"))):
        if p and wavs is not None:
            wavs[label] = out.parent / Path(p["pcm_file"]).with_suffix(".wav").name
    asr = {}
    if wavs and all(w.is_file() for w in wavs.values()):
        try:
            asr = asr_content_check(dj, out, d["text"], wavs)
        except Exception as e:  # noqa: BLE001 - reference-only, record honestly
            asr = {"skipped": f"ASR reference pass failed: {type(e).__name__}: {e}"}
    else:
        asr = {"skipped": "wav files unavailable"}
    if "results" in asr:
        ref = asr["results"].get("baseline16k", {}).get("cer")
        for k in ("24k", "48k"):
            c = asr["results"].get(k, {}).get("cer")
            if c is not None and ref is not None:
                checks[f"{k}_asr_cer_within_reference_band"] = c <= max(0.35, ref + 0.10)
        for k in ("24k", "48k"):
            env = content.get(k, {}).get("envelope_vs_16k_baseline")
            if env:
                checks[f"{k}_envelope_corr>=0.8"] = env["pearson_r"] >= 0.8
    checks["no_clipping_all_phases"] = all(
        content.get(k, {}).get("pcm", {}).get("clipped_samples", 1) == 0 for k in ("24k", "48k")
    )
    verdict = "PASS" if all(checks.values()) else "FAIL"
    result = {
        "test_id": "TEST-TTS-006",
        "env_level": "E4",
        "text": d["text"],
        "text_id_arg": args.text_id or None,
        "text_chars": d.get("text_chars"),
        "voice_id": d.get("voice_id"),
        "style": d.get("style"),
        "duration_criterion": "|duration(rate output) - duration(same-text 16k raw)| / 16k <= 1% (docs/11)",
        "baseline_16k": {"pcm_samples": n16, "duration_s": round(dur16, 4),
                          "pcm_sha256": base.get("pcm_sha256"),
                          "first_audio_ms": base.get("first_audio_ms"),
                          "wav_file": "e4-006-16k-run1.wav"},
        "engine_determinism_probe": det,
        "rates": rates,
        "content": content,
        "reference_asr": asr,
        "listening_check": {
            "status": "manual-review-required",
            "reason": "本机唯一物理播放设备用户音量 ~2%（既有用户设置，不改写）；主观听感/无杂音判定留人工复核位",
            "objective_proxies": "clipped=0、最长静音段、包络相关、参考 ASR 可懂度（见 content/reference_asr）",
        },
        "checks": checks,
        "failed_checks": [k for k, v in checks.items() if not v],
        "verdict": verdict,
        "run_started_at": d.get("run_started_at"),
        "computed_at": datetime.now().astimezone().isoformat(timespec="seconds"),
        "notes": "24k/48k 均经真服务出口重采样 + harness 实播物理默认 Sink；E3/Fake 数字未混入。"
                 "参考 ASR 仅证明可懂内容不随重采样崩坏（无变速），不作音质判据（docs/21）。",
    }
    out.write_text(json.dumps(result, ensure_ascii=False, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    e24 = rates.get("24k", {}).get("duration_error_pct")
    e48 = rates.get("48k", {}).get("duration_error_pct")
    print(f"TEST-TTS-006: err24={e24}% err48={e48}% -> {verdict}")
    return 0 if verdict == "PASS" else 1


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--test", required=True, choices=["001", "002", "004", "006"])
    ap.add_argument("--driver-json", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--freeze-json", default=None)
    ap.add_argument("--text-id", default=None)
    ap.add_argument("--driver-rc", default="0")
    args = ap.parse_args()
    if args.test == "001":
        return stats_001(args)
    if args.test == "002":
        return stats_002(args)
    if args.test == "004":
        return stats_004(args)
    return stats_006(args)


if __name__ == "__main__":
    raise SystemExit(main())
