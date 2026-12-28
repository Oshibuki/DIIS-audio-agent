#!/usr/bin/env python3
"""P6-V8 (#77) barge-in E4 analysis helpers.

Pure-Python (stdlib) verdict logic for the external-loopback measurements
collected by scripts/acceptance/brg-e4-driver.ts through
diis-barge-in-harness. Kept separate from the CLI so tests/python can exercise
every check and failure mode without a device (E3 model, never E4 numbers).

Conventions (docs/23):
  * STOP ACCEPTED latency = control-channel send (CLOCK_MONOTONIC ns) ->
    StopReceipt.accepted_ns; measured on the same monotonic clock.
  * PHYSICAL SILENCE latency = accepted_ns -> external-loopback silence point
    (Hann-windowed Goertzel level at the registered playback tone below the
    frozen threshold for >= 50 ms). Confirmed point = frame that completes the
    hold (conservative); both onset and confirmed instants are recorded.
  * False/true interruption counts come only from real gate decisions in the
    harness observation stream within the annotated stimulus windows.
"""
import hashlib
import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import asr_metrics  # noqa: E402  (shared percentile interpolation convention)

DEFAULT_FREEZE = {
    "schema": "diis.brg-e4-freeze.v1",
    "dec": "DEC-P6-005",
    "recorded_at": None,
    "playback_tone_hz": 4000.0,
    "playback_tone_level": 0.9,
    "external_loopback_threshold_dbfs": -54.0,
    "silence_hold_ms": 50,
    "tone_present_dbfs": -52.0,
    "tone_present_frames": 3,
    "stimulus_probe_hz": 3000.0,
    "stimulus_present_dbfs": -56.0,
    "stimulus_amplitude": 0.9,
    "levels": [
        {"name": "low", "prime_frames": 40},
        {"name": "mid", "prime_frames": 110},
        {"name": "high", "prime_frames": 195},
    ],
    "trials_per_level": 10,
    "interruptions_per_session": 20,
    "stimulus_duration_ms": 250,
    "stimulus_gap_ms": 450,
    "stimulus_window_tail_ms": 350,
    "thresholds": {
        "BRG-003": {"auto_interrupts_max": 0},
        "BRG-007": {"p95_ms_max": 50.0, "proposed_p95_ms_max": 50.0},
        "BRG-008": {"p95_ms_max": 250.0, "proposed_p95_ms_max": 250.0},
    },
}

TTS_TEXT_MANIFEST = [
    {"id": "tts-pb-01", "text": "今天天气很好，我们一起去公园散步。"},
    {"id": "tts-pb-02", "text": "请帮我查一下明天到上海的高铁车次。"},
    {"id": "tts-pb-03", "text": "这个故事讲述了一个小镇多年来的变化。"},
    {"id": "tts-pb-04", "text": "播放一首轻松的音乐，然后提醒我十分钟后休息。"},
    {"id": "tts-pb-05", "text": "现在是下午三点，会议室已经准备好了。"},
    {"id": "tts-pb-06", "text": "图书馆里很安静，只能听到翻书的声音。"},
    {"id": "tts-pb-07", "text": "外面下着小雨，记得出门带伞。"},
    {"id": "tts-pb-08", "text": "菜单上有热汤、米饭和新鲜的蔬菜。"},
]
TTS_MANIFEST_SHA256 = "c8f776a1a2c427488247454f0a96c094ddeda4bee334ea6f8e38a672d7917b76"

DEFAULT_V10 = {
    "schema": "diis.brg-e4-freeze.v10",
    "dec": "DEC-P6-008",
    "method_dec": "DEC-P6-009",
    "recorded_at": None,
    "recorded_before_formal_data": False,
    "aec": "apm",
    "min_near_end_ms": 150,
    "energy_enter_dbfs": -40.0,
    "energy_exit_dbfs": -50.0,
    "gap_max_missing_frames": 20,
    "convergence_timeout_ms": 10000,
    "max_observation_gap_ms": 500,
    "manual_review_fraction": 0.10,
    "stimulus": {"baseline_ms": 1000, "present_delta_db": 3.0, "window_tail_ms": 350},
    "tts_playback": {
        "dec": "DEC-P6-010",
        "recorded_at": None,
        "recorded_before_formal_data": False,
        "source": "tts",
        "engine": "ltvox",
        "provider": "diis-tts-ltvox-service via src/tts TtsServiceProvider (real engine, fake excluded)",
        "format": {"sample_rate": 48000, "channels": 1, "format": "s16le"},
        "voice_id": "ltvox-01",
        "style": 1,
        "text_manifest": TTS_TEXT_MANIFEST,
        "manifest_sha256": TTS_MANIFEST_SHA256,
        "sentence_gap_ms": 200,
        "loop": True,
        "pcm_dir_convention": "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/brg-playback-tts/",
        "ready_metric": "broadband_rms",
        "ready_baseline_frames": 10,
        "ready_delta_db": 3.0,
        "ready_hold_frames": 3,
        "silence_metric": "broadband_rms",
        "silence_delta_db": 2.0,
        "silence_hold_frames": 5,
    },
    "thresholds": {
        "BRG-001": {"interruptions_per_10min_max": 1, "proposed_interruptions_per_10min_max": 1},
        "BRG-002": {"miss_rate_max": 0.10, "proposed_miss_rate_max": 0.10,
                    "p95_ms_max": 300.0, "proposed_p95_ms_max": 300.0},
        "BRG-009": {"report_only": True, "pass_threshold": None},
        "BRG-010": {"report_only": True, "pass_threshold": None, "cells_total": 60},
    },
    "samples": {
        "BRG-001": {"rounds": 3, "round_seconds": 600, "restart_segment_on_auto_stop": True,
                    "playback_material": "real TTS synthesis (LtVox via src/tts) 48 kHz mono s16le PCM looped by diis-barge-in-harness --pcm (DEC-P6-010)"},
        "BRG-002": {"interruptions": 50, "min_gap_seconds": 5, "schedule": []},
        "BRG-009": {"min_playback_seconds": 7200, "bin_seconds": 1800,
                    "interference_subsets": ["barge-nonvoice", "barge-bg"],
                    "interference_items": 20, "interference_take": "take01",
                    "interference_gap_ms": 2000, "min_loop_rounds": 1},
        "BRG-010": {"cells_total": 60, "repetitions_per_cell": 1, "sentences": [],
                    "volume_levels": ["low", "medium", "high"], "distances_m": [0.5, 2.0],
                    "conditions": [], "spl_required": True},
    },
}
DEFAULT_FREEZE["v10"] = DEFAULT_V10

MS = 1_000_000.0
NS_PER_MS = 1_000_000.0
NS_PER_S = 1_000_000_000.0


def _deep_merge(dst, src):
    for key, value in src.items():
        if isinstance(value, dict) and isinstance(dst.get(key), dict):
            _deep_merge(dst[key], value)
        else:
            dst[key] = value
    return dst


def load_freeze(path=None):
    freeze = json.loads(json.dumps(DEFAULT_FREEZE))
    if path is not None:
        data = json.loads(Path(path).read_text(encoding="utf-8"))
        _deep_merge(freeze, data)
    return freeze


def load_json(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def file_meta(path):
    p = Path(path)
    if not p.exists():
        return None
    digest = hashlib.sha256()
    with open(p, "rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 16), b""):
            digest.update(chunk)
    return {"bytes": p.stat().st_size, "sha256": digest.hexdigest()}


def iter_jsonl(path):
    with open(path, "r", encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if not line:
                continue
            try:
                yield json.loads(line)
            except json.JSONDecodeError:
                continue


def load_jsonl(path):
    return list(iter_jsonl(path))


def summarize(values):
    vals = [float(v) for v in values if v is not None and math.isfinite(float(v))]
    if not vals:
        return {"count": 0, "mean": None, "min": None, "max": None, "p50": None, "p95": None}
    return {
        "count": len(vals),
        "mean": round(sum(vals) / len(vals), 3),
        "min": round(min(vals), 3),
        "max": round(max(vals), 3),
        "p50": round(asr_metrics.percentile(vals, 50), 3),
        "p95": round(asr_metrics.percentile(vals, 95), 3),
    }


def hold_frames_of(freeze):
    return max(1, int(math.ceil(float(freeze["silence_hold_ms"]) / 10.0)))


def detect_silence_from_frames(frames, accepted_ns, threshold_dbfs, hold_frames):
    """Independent recomputation of the external-loopback silence point from
    the raw per-frame JSONL (same rule as LoopbackSilenceMonitor)."""
    run = 0
    onset = None
    breaks = 0
    for frame in frames:
        ts = int(frame["t_ns"])
        if ts < accepted_ns:
            continue
        if frame.get("disc", False):
            if run > 0:
                breaks += 1
            run = 0
            continue
        if float(frame["tone_dbfs"]) < threshold_dbfs:
            if run == 0:
                onset = ts
            run += 1
            if run >= hold_frames:
                return {
                    "confirmed": True,
                    "onset_ns": onset,
                    "confirmed_ns": ts,
                    "quiet_frames": run,
                    "breaks": breaks,
                }
        else:
            if run > 0:
                breaks += 1
            run = 0
    return {
        "confirmed": False,
        "onset_ns": onset,
        "confirmed_ns": None,
        "quiet_frames": run,
        "breaks": breaks,
    }


def ledger_stats(rows):
    ledger = [r for r in rows if "seq" in r and "end" in r]
    summary_rows = [r for r in rows if r.get("kind") == "cutoff_summary"]
    violations = []
    prev_end = None
    for i, row in enumerate(ledger):
        start = int(row["start"])
        end = int(row["end"])
        if end <= start:
            violations.append(f"row{i}: end<=start")
        if prev_end is not None and start != prev_end:
            violations.append(f"row{i}: cursor gap {prev_end}->{start}")
        prev_end = end
    return {
        "rows": len(ledger),
        "last_end": prev_end,
        "cursor_violations": violations,
        "cutoff_summary": summary_rows[-1] if summary_rows else None,
    }


def _int_or(value, default=-1):
    if isinstance(value, bool):
        return default
    if isinstance(value, (int, float)):
        return int(value)
    if isinstance(value, str) and value.isdigit():
        return int(value)
    return default


def _base_checks(checks, name, ok, detail=""):
    checks.append({"name": name, "ok": bool(ok), "detail": detail})
    return bool(ok)


def _receipt_shape(receipt):
    if not isinstance(receipt, dict):
        return False, "not an object"
    if sorted(receipt.keys()) != ["accepted_ns", "playback_tx_id", "submitted_frontier"]:
        return False, f"keys={sorted(receipt.keys())}"
    if not isinstance(receipt["playback_tx_id"], str) or not receipt["playback_tx_id"]:
        return False, "playback_tx_id"
    accepted = receipt["accepted_ns"]
    if not isinstance(accepted, str) or not accepted.isdigit() or not (1 <= len(accepted) <= 20):
        return False, "accepted_ns"
    if not isinstance(receipt["submitted_frontier"], int) or receipt["submitted_frontier"] < 0:
        return False, "submitted_frontier"
    return True, ""


def _load_trial(raw_dir, trial):
    files = trial["files"]
    stats_path = raw_dir / files["stats"]
    stats = load_json(stats_path)
    loopback = load_jsonl(raw_dir / files["loopback"])
    ledger = load_jsonl(raw_dir / files["ledger"])
    wav_path = raw_dir / files["loopback_wav"]
    return stats, loopback, ledger, wav_path


def analyze_stop_trial(raw_dir, trial, freeze):
    """One stop trial: StopReceipt completeness + accepted latency + external
    loopback silence recomputation + cutoff ledger identity."""
    raw_dir = Path(raw_dir)
    threshold = float(freeze["external_loopback_threshold_dbfs"])
    hold_frames = hold_frames_of(freeze)
    checks = []
    out = {"id": trial["id"], "level": trial["level"], "prime_frames": trial["prime_frames"]}
    try:
        stats, loopback, ledger_rows, wav_path = _load_trial(raw_dir, trial)
    except Exception as exc:  # noqa: BLE001
        out["error"] = str(exc)
        _base_checks(checks, "artifacts-readable", False, str(exc))
        out["checks"] = checks
        out["ok"] = False
        return out

    receipt = trial.get("receipt")
    shape_ok, shape_detail = _receipt_shape(receipt)
    _base_checks(checks, "receipt-shape", shape_ok, shape_detail)
    _base_checks(checks, "harness-exit-zero", trial.get("harness_exit") == 0,
                 f"exit={trial.get('harness_exit')}")
    _base_checks(checks, "harness-exit-silence-confirmed", stats.get("exit") == "silence_confirmed",
                 f"exit={stats.get('exit')}")
    _base_checks(checks, "stop-accepted", stats.get("stop_accepted") is True)
    _base_checks(checks, "stop-source-non-voice", stats.get("stop_source") == "non_voice_confirmation")
    _base_checks(checks, "cutoff-enabled", stats.get("cutoff_enabled") is True)
    _base_checks(checks, "tone-present-pre-stop",
                 float(stats.get("pre_stop_tone_max_dbfs", -120.0)) >= float(freeze["tone_present_dbfs"]),
                 f"pre_stop_max={stats.get('pre_stop_tone_max_dbfs')}")

    accepted_ns = None
    sent_ns = None
    accepted_ms = None
    silence_ms = None
    silence_onset_ms = None
    recomputed = None
    if shape_ok:
        accepted_ns = int(receipt["accepted_ns"])
        sent_ns = int(trial["sent_ns"])
        _base_checks(checks, "receipt-matches-harness-accepted",
                     accepted_ns == _int_or(stats.get("accepted_ns")),
                     f"receipt={accepted_ns} stats={stats.get('accepted_ns')}")
        _base_checks(checks, "receipt-tx-matches",
                     receipt["playback_tx_id"] == stats.get("control", {}).get("playback_tx_id"))
        _base_checks(checks, "receipt-frontier-matches-stats",
                     receipt["submitted_frontier"] == _int_or(stats.get("submitted_samples_at_stop")),
                     f"receipt={receipt['submitted_frontier']} stats={stats.get('submitted_samples_at_stop')}")
        _base_checks(checks, "send-not-after-accepted", accepted_ns >= sent_ns,
                     f"accepted-sent={(accepted_ns - sent_ns) / MS:.3f}ms")
        accepted_ms = (accepted_ns - sent_ns) / MS
        out["accepted_latency_ms"] = round(accepted_ms, 3)
        out["sent_ns"] = str(sent_ns)
        out["accepted_ns"] = str(accepted_ns)
        out["received_ns"] = trial.get("received_ns")
        out["client_receipt_after_accepted_ms"] = (
            round((int(trial["received_ns"]) - accepted_ns) / MS, 3) if trial.get("received_ns") else None
        )

        recomputed = detect_silence_from_frames(loopback, accepted_ns, threshold, hold_frames)
        out["silence_recomputed"] = recomputed
        harness_confirmed = stats.get("silence_confirmed_ns", 0)
        _base_checks(checks, "external-loopback-silence-detected", recomputed["confirmed"] is True)
        _base_checks(checks, "silence-confirmed-matches-harness",
                     recomputed["confirmed_ns"] == int(harness_confirmed),
                     f"recomputed={recomputed['confirmed_ns']} harness={harness_confirmed}")
        if recomputed["confirmed"]:
            silence_ms = (int(recomputed["confirmed_ns"]) - accepted_ns) / MS
            silence_onset_ms = (int(recomputed["onset_ns"]) - accepted_ns) / MS
            out["silence_latency_ms"] = round(silence_ms, 3)
            out["silence_onset_latency_ms"] = round(silence_onset_ms, 3)
            out["silence_confirmed_ns"] = str(recomputed["confirmed_ns"])
            out["silence_onset_ns"] = str(recomputed["onset_ns"])
            out["silence_quiet_frames"] = recomputed["quiet_frames"]
            out["silence_breaks"] = recomputed["breaks"]

    ls = ledger_stats(ledger_rows)
    out["ledger_rows"] = ls["rows"]
    out["ledger_cursor_violations"] = len(ls["cursor_violations"])
    _base_checks(checks, "ledger-cursor-dense", not ls["cursor_violations"],
                 "; ".join(ls["cursor_violations"][:3]))
    if shape_ok and ls["last_end"] is not None:
        _base_checks(checks, "ledger-last-end-equals-frontier",
                     ls["last_end"] == receipt["submitted_frontier"],
                     f"last_end={ls['last_end']} frontier={receipt['submitted_frontier']}")
    _base_checks(checks, "ledger-non-empty", ls["rows"] > 0)
    _base_checks(checks, "ledger-overflow-zero", int(stats.get("ledger_overflow", 0)) == 0,
                 f"overflow={stats.get('ledger_overflow')}")

    submitted = _int_or(stats.get("submitted_frames"))
    written = _int_or(stats.get("written_frames"))
    stale = _int_or(stats.get("discarded_stale_frames"))
    unwritten = _int_or(stats.get("discarded_unwritten"))
    identity = submitted == written + stale + unwritten and submitted >= 0
    out["ledger_identity"] = {
        "submitted_frames": submitted,
        "written_frames": written,
        "discarded_stale_frames": stale,
        "discarded_unwritten": unwritten,
        "drain_zero_frames": int(stats.get("drain_zero_frames", 0)),
        "drain_complete_ns": stats.get("drain_complete_ns"),
        "ok": identity,
    }
    _base_checks(checks, "ledger-identity", identity,
                 f"submitted={submitted} written={written} stale={stale} unwritten={unwritten}")
    _base_checks(checks, "stats-ledger-identity-flag", stats.get("ledger_identity_ok") is True)
    _base_checks(checks, "written-frames-equal-ledger-rows", written == ls["rows"],
                 f"written={written} rows={ls['rows']}")
    _base_checks(checks, "cutoff-drain-zero-recorded", int(stats.get("drain_zero_frames", 0)) >= 1)
    _base_checks(checks, "cutoff-drain-complete",
                 stats.get("drain_complete") is True and int(stats.get("drain_complete_ns", 0)) > 0)

    ps = stats.get("control", {}).get("physical_silence")
    _base_checks(checks, "physical-silence-recorded",
                 stats.get("physical_silence_recorded") is True and isinstance(ps, dict))
    if isinstance(ps, dict) and recomputed is not None:
        _base_checks(checks, "physical-silence-method", ps.get("method") == "external_loopback")
        _base_checks(checks, "physical-silence-observed-equals-recomputed",
                     ps.get("observed_ns") == str(recomputed.get("confirmed_ns")),
                     f"observed={ps.get('observed_ns')} recomputed={recomputed.get('confirmed_ns')}")
        _base_checks(checks, "physical-silence-identity", ps.get("ledger_identity_ok") is True)

    _base_checks(checks, "loopback-wav-present",
                 wav_path.exists() and wav_path.stat().st_size > 44,
                 f"bytes={wav_path.stat().st_size if wav_path.exists() else 0}")
    _base_checks(checks, "loopback-frames-present", len(loopback) >= 10,
                 f"frames={len(loopback)}")
    out["loopback_wav"] = file_meta(wav_path)

    out["checks"] = checks
    out["ok"] = all(c["ok"] for c in checks)
    return out


def evaluate_007_008(driver, freeze, raw_dir, smoke=False):
    raw_dir = Path(raw_dir)
    trials = driver.get("trials", [])
    analysed = [analyze_stop_trial(raw_dir, t, freeze) for t in trials]
    levels = [lv["name"] for lv in freeze["levels"]]
    per_level = {name: [a for a in analysed if a["level"] == name] for name in levels}
    accepted = [a["accepted_latency_ms"] for a in analysed if a.get("accepted_latency_ms") is not None]
    silence = [a["silence_latency_ms"] for a in analysed if a.get("silence_latency_ms") is not None]
    onset = [a.get("silence_onset_latency_ms") for a in analysed
             if a.get("silence_onset_latency_ms") is not None]

    checks = []
    if not smoke:
        min_trials = int(freeze["trials_per_level"]) * len(levels)
        _base_checks(checks, "trial-count", len(trials) >= min_trials,
                     f"n={len(trials)} need>={min_trials}")
        for name in levels:
            _base_checks(checks, f"level-{name}-count",
                         len(per_level[name]) >= int(freeze["trials_per_level"]),
                         f"n={len(per_level[name])}")
        _base_checks(checks, "all-trials-clean", all(a["ok"] for a in analysed),
                     "; ".join(f"{a['id']}:{[c['name'] for c in a['checks'] if not c['ok']]}" for a in analysed if not a["ok"])[:300])

        thr7 = float(freeze["thresholds"]["BRG-007"]["p95_ms_max"])
        thr8 = float(freeze["thresholds"]["BRG-008"]["p95_ms_max"])
        _base_checks(checks, "brg-007-threshold-not-widened",
                     thr7 == float(freeze["thresholds"]["BRG-007"].get("proposed_p95_ms_max", 50.0)),
                     f"frozen={thr7}")
        _base_checks(checks, "brg-008-threshold-not-widened",
                     thr8 == float(freeze["thresholds"]["BRG-008"].get("proposed_p95_ms_max", 250.0)),
                     f"frozen={thr8}")
        acc_stats = summarize(accepted)
        sil_stats = summarize(silence)
        _base_checks(checks, "brg-007-p95-le-50ms",
                     acc_stats["p95"] is not None and acc_stats["p95"] <= thr7,
                     f"p95={acc_stats['p95']}ms <= {thr7}ms")
        _base_checks(checks, "brg-008-p95-le-250ms",
                     sil_stats["p95"] is not None and sil_stats["p95"] <= thr8,
                     f"p95={sil_stats['p95']}ms <= {thr8}ms")
        _base_checks(checks, "receipt-completeness-100pct",
                     all(len(a.get("checks", [])) > 0 and a["ok"] for a in analysed))
        _base_checks(checks, "ledger-identity-violations-zero",
                     all(a.get("ledger_identity", {}).get("ok") for a in analysed))
    else:
        acc_stats = summarize(accepted)
        sil_stats = summarize(silence)

    review_ids = []
    for level_name in levels:
        first = next((a for a in analysed if a["level"] == level_name), None)
        if first is not None:
            review_ids.append(first["id"])
    worst = max((a for a in analysed if a.get("silence_latency_ms") is not None),
                key=lambda a: a["silence_latency_ms"], default=None)
    if worst is not None and worst["id"] not in review_ids:
        review_ids.append(worst["id"])
    review_sample = [
        {
            "trial_id": a["id"],
            "level": a["level"],
            "loopback_wav": a.get("loopback_wav"),
            "accepted_latency_ms": a.get("accepted_latency_ms"),
            "silence_latency_ms": a.get("silence_latency_ms"),
        }
        for a in analysed if a["id"] in review_ids
    ]
    summary = {
        "test": "TEST-BRG-007/008",
        "env_level": "E4",
        "case": "smoke" if smoke else "007-008",
        "smoke": bool(smoke),
        "claims_pass": (not smoke) and all(c["ok"] for c in checks),
        "thresholds": freeze["thresholds"],
        "frozen_at": freeze.get("recorded_at"),
        "freeze_dec": freeze.get("dec"),
        "measurement": {
            "playback_tone_hz": freeze["playback_tone_hz"],
            "external_loopback_threshold_dbfs": freeze["external_loopback_threshold_dbfs"],
            "silence_hold_ms": freeze["silence_hold_ms"],
            "levels": freeze["levels"],
        },
        "n_trials": len(trials),
        "per_level_counts": {name: len(per_level[name]) for name in levels},
        "stop_accepted_latency_ms": acc_stats,
        "physical_silence_latency_ms": sil_stats,
        "physical_silence_onset_latency_ms": summarize(onset),
        "manual_review": {
            "status": "pending_owner",
            "note": "负责人按 docs/23 抽听外部回采 WAV（≥10%：三档首例 + 最大静音延迟例）并签名；脚本不代签",
            "sample": review_sample,
        },
        "trials": analysed,
        "checks": checks,
        "verdict": "PASS" if (not smoke) and all(c["ok"] for c in checks) else (
            "INFO" if smoke else "FAIL"),
    }
    return summary


def _probe_value(frame, probe_hz):
    probes = frame.get("probes") or {}
    best = None
    for key, value in probes.items():
        try:
            if abs(float(key) - float(probe_hz)) < 0.51:
                best = float(value)
        except (TypeError, ValueError):
            continue
    return best


def analyze_003_session(raw_dir, session, freeze):
    raw_dir = Path(raw_dir)
    checks = []
    out = {"entry": session.get("entry"), "windows_expected": len(session.get("windows", []))}
    try:
        files = session["files"]
        stats = load_json(raw_dir / files["stats"])
        loopback = load_jsonl(raw_dir / files["loopback"])
        observations = load_jsonl(raw_dir / files["observations"])
        ledger_rows = load_jsonl(raw_dir / files["ledger"])
    except Exception as exc:  # noqa: BLE001
        out["error"] = str(exc)
        _base_checks(checks, "artifacts-readable", False, str(exc))
        out["checks"] = checks
        out["ok"] = False
        return out

    probe_hz = float(freeze["stimulus_probe_hz"])
    stim_threshold = float(freeze["stimulus_present_dbfs"])
    tail_ns = int(float(freeze.get("stimulus_window_tail_ms", 350)) * MS)
    windows = session.get("windows", [])
    window_results = []
    reason_counts = {}
    interrupt_count = 0
    for win in windows:
        lo = int(win["onset_ns"])
        hi = int(win["offset_ns"]) + tail_ns
        loop_frames = [f for f in loopback if lo <= int(f["t_ns"]) <= hi]
        stim_frames = []
        for f in loop_frames:
            val = _probe_value(f, probe_hz)
            if val is not None and val >= stim_threshold:
                stim_frames.append(val)
        obs_frames = [o for o in observations if lo <= int(o["t_ns"]) <= hi]
        reasons = {}
        interrupts = 0
        for o in obs_frames:
            reason = o.get("reason", "UNKNOWN")
            reasons[reason] = reasons.get(reason, 0) + 1
            reason_counts[reason] = reason_counts.get(reason, 0) + 1
            if o.get("interrupt") is True:
                interrupts += 1
        interrupt_count += interrupts
        gate_ok = len(obs_frames) >= 3 and set(reasons.keys()) == {"AEC_UNAVAILABLE"} and interrupts == 0
        stim_ok = len(stim_frames) >= 3
        window_results.append({
            "index": win.get("index"),
            "onset_ns": str(lo),
            "offset_ns": str(int(win["offset_ns"])),
            "stimulus_frames": len(stim_frames),
            "stimulus_peak_dbfs": round(max(stim_frames), 2) if stim_frames else None,
            "observation_frames": len(obs_frames),
            "reasons": reasons,
            "interrupts": interrupts,
            "stimulus_detected": stim_ok,
            "gate_ok": gate_ok,
        })
    out["loopback_wav"] = file_meta(raw_dir / files["loopback_wav"])
    out["windows"] = window_results
    out["stimulus_windows_detected"] = sum(1 for w in window_results if w["stimulus_detected"])
    out["gate_windows_ok"] = sum(1 for w in window_results if w["gate_ok"])
    out["reason_counts"] = reason_counts
    out["interrupts_in_windows"] = interrupt_count

    expected = int(freeze["interruptions_per_session"])
    _base_checks(checks, "interruption-count", len(windows) == expected, f"n={len(windows)} need={expected}")
    _base_checks(checks, "stimulus-acoustically-detected-all",
                 len(windows) == expected and all(w["stimulus_detected"] for w in window_results),
                 f"detected={out['stimulus_windows_detected']}/{expected}")
    _base_checks(checks, "gate-reason-aec-unavailable-all",
                 len(windows) == expected and all(w["gate_ok"] for w in window_results),
                 f"windows_ok={out['gate_windows_ok']}/{expected}")
    _base_checks(checks, "gate-interrupts-zero", interrupt_count == 0, f"interrupts={interrupt_count}")

    engine = stats.get("engine", {})
    control = stats.get("control", {})
    out["engine_auto_stops"] = engine.get("auto_stops")
    _base_checks(checks, "engine-auto-stops-zero", int(engine.get("auto_stops", -1)) == 0,
                 f"auto_stops={engine.get('auto_stops')}")
    _base_checks(checks, "engine-physical-state-silent", engine.get("state") == "SILENT",
                 f"state={engine.get('state')}")
    _base_checks(checks, "control-last-interrupt-false", control.get("last_interrupt") is False)
    _base_checks(checks, "aec-health-unavailable", engine.get("aec_health") == "UNAVAILABLE",
                 f"health={engine.get('aec_health')}")
    _base_checks(checks, "no-observation-interrupts",
                 all(o.get("interrupt") is False for o in observations))

    status_before = session.get("status_before_stop") or {}
    _base_checks(checks, "status-before-stop-aec-unavailable",
                 status_before.get("aec_health") == "UNAVAILABLE" and
                 status_before.get("gate_reason") == "AEC_UNAVAILABLE" and
                 status_before.get("last_interrupt") is False,
                 f"health={status_before.get('aec_health')} reason={status_before.get('gate_reason')}")

    receipt = session.get("receipt")
    shape_ok, shape_detail = _receipt_shape(receipt)
    _base_checks(checks, "explicit-stop-receipt-shape", shape_ok, shape_detail)
    _base_checks(checks, "explicit-stop-source",
                 control.get("last_stop_source") == "non_voice_confirmation" and
                 session.get("source", "non_voice_confirmation") == "non_voice_confirmation")
    _base_checks(checks, "explicit-stop-accepted", stats.get("stop_accepted") is True)
    if shape_ok:
        accepted_ns = int(receipt["accepted_ns"])
        _base_checks(checks, "receipt-matches-harness",
                     accepted_ns == _int_or(stats.get("accepted_ns")) and
                     receipt["submitted_frontier"] == _int_or(stats.get("submitted_samples_at_stop")))
        recomputed = detect_silence_from_frames(
            loopback, accepted_ns,
            float(freeze["external_loopback_threshold_dbfs"]), hold_frames_of(freeze))
        out["silence_recomputed"] = recomputed
        _base_checks(checks, "fast-drain-silence-detected", recomputed["confirmed"] is True)
        ls = ledger_stats(ledger_rows)
        out["ledger_rows"] = ls["rows"]
        _base_checks(checks, "ledger-cursor-dense", not ls["cursor_violations"])
        _base_checks(checks, "ledger-last-end-equals-frontier",
                     ls["last_end"] is not None and ls["last_end"] == receipt["submitted_frontier"])
        submitted = _int_or(stats.get("submitted_frames"))
        written = _int_or(stats.get("written_frames"))
        stale = _int_or(stats.get("discarded_stale_frames"))
        unwritten = _int_or(stats.get("discarded_unwritten"))
        identity = submitted == written + stale + unwritten
        out["ledger_identity"] = {
            "submitted_frames": submitted,
            "written_frames": written,
            "discarded_stale_frames": stale,
            "discarded_unwritten": unwritten,
            "drain_zero_frames": stats.get("drain_zero_frames"),
            "ok": identity,
        }
        _base_checks(checks, "ledger-identity", identity)
        _base_checks(checks, "written-frames-equal-ledger-rows", written == ls["rows"],
                     f"written={written} rows={ls['rows']}")
        _base_checks(checks, "physical-silence-recorded",
                     stats.get("physical_silence_recorded") is True and
                     isinstance(control.get("physical_silence"), dict) and
                     control["physical_silence"].get("method") == "external_loopback")
        if recomputed["confirmed"]:
            latency_ms = (int(recomputed["confirmed_ns"]) - accepted_ns) / MS
            out["accepted_ns"] = str(accepted_ns)
            out["silence_confirmed_ns"] = str(recomputed["confirmed_ns"])
            out["explicit_stop_silence_latency_ms"] = round(latency_ms, 3)
            out["explicit_stop_within_250ms"] = latency_ms <= 250.0
            if session.get("sent_ns"):
                out["command_to_accepted_ms"] = round((accepted_ns - int(session["sent_ns"])) / MS, 3)
            _base_checks(checks, "physical-silence-observed-matches",
                         control["physical_silence"]["observed_ns"] == str(recomputed["confirmed_ns"]))
            _base_checks(checks, "silence-within-250ms",
                         latency_ms <= float(freeze["thresholds"]["BRG-008"]["p95_ms_max"]),
                         f"latency={latency_ms:.3f}ms")

    out["checks"] = checks
    out["ok"] = all(c["ok"] for c in checks)
    return out


def evaluate_003(driver, freeze, raw_dir):
    sessions = [analyze_003_session(raw_dir, s, freeze) for s in driver.get("sessions", [])]
    entries = sorted(s.get("entry") for s in driver.get("sessions", []))
    checks = []
    _base_checks(checks, "both-entries-present", entries == ["cli", "web"], f"entries={entries}")
    _base_checks(checks, "all-sessions-clean", all(s["ok"] for s in sessions),
                 "; ".join(f"{s['entry']}:{[c['name'] for c in s['checks'] if not c['ok']]}"
                           for s in sessions if not s["ok"])[:300])
    auto_interrupts = sum(
        int(s.get("interrupts_in_windows", 0)) + max(0, int(s.get("engine_auto_stops") or 0))
        for s in sessions
    )
    summary = {
        "test": "TEST-BRG-003",
        "env_level": "E4",
        "case": "003",
        "claims_pass": all(c["ok"] for c in checks),
        "frozen_at": freeze.get("recorded_at"),
        "freeze_dec": freeze.get("dec"),
        "measurement": {
            "aec": "disabled (health UNAVAILABLE)",
            "interruptions_per_session": freeze["interruptions_per_session"],
            "stimulus": {
                "probe_hz": freeze["stimulus_probe_hz"],
                "present_dbfs": freeze["stimulus_present_dbfs"],
                "source": "fixture tone bursts played through the physical default sink; "
                          "presence verified at the external HDA capture boundary",
            },
        },
        "interruptions_per_session": {s.get("entry"): len(s.get("windows", []))
                                      for s in driver.get("sessions", [])},
        "auto_interrupts": auto_interrupts,
        "manual_review": {
            "status": "pending_owner",
            "note": "负责人按 docs/23 抽听外部回采 WAV 并复核 20 个夹具窗口标注；全量复核结论与签名由负责人录入",
            "sessions": [
                {"entry": s.get("entry"), "loopback_wav": s.get("loopback_wav"),
                 "explicit_stop_silence_latency_ms": s.get("explicit_stop_silence_latency_ms")}
                for s in sessions
            ],
        },
        "sessions": sessions,
        "checks": checks,
        "verdict": "PASS" if all(c["ok"] for c in checks) else "FAIL",
    }
    return summary


def evaluate_smoke(driver, freeze, raw_dir):
    raw_dir = Path(raw_dir)
    rows = []
    for trial in driver.get("trials", []):
        try:
            stats, loopback, _, _ = _load_trial(raw_dir, trial)
        except Exception as exc:  # noqa: BLE001
            rows.append({"id": trial["id"], "error": str(exc)})
            continue
        accepted = int(stats.get("accepted_ns", 0))
        confirmed = int(stats.get("silence_confirmed_ns", 0))
        ready_ns = int(trial.get("ready_event", {}).get("t_ns", 0))
        tone_present = [float(f["tone_dbfs"]) for f in loopback
                        if ready_ns <= int(f["t_ns"]) <= accepted]
        pre_start = [float(f["tone_dbfs"]) for f in loopback
                     if int(f["t_ns"]) < int(stats.get("playback_started_ns", 0))]
        post_silence = [float(f["tone_dbfs"]) for f in loopback
                        if confirmed > 0 and int(f["t_ns"]) >= confirmed]
        rows.append({
            "id": trial["id"],
            "level": trial["level"],
            "prime_frames": trial["prime_frames"],
            "ready_tone_dbfs": stats.get("ready_tone_dbfs"),
            "pre_stop_tone_max_dbfs": stats.get("pre_stop_tone_max_dbfs"),
            "tone_present_frames": len(tone_present),
            "tone_present_dbfs": summarize(tone_present),
            "quiet_frames": len(post_silence),
            "quiet_dbfs": summarize(post_silence),
            "pre_start_quiet_dbfs": summarize(pre_start),
            "broadband_quiet_rms_dbfs": summarize(
                [float(f["rms_dbfs"]) for f in loopback if confirmed > 0 and int(f["t_ns"]) >= confirmed]),
        })
    tone_mins = [r["tone_present_dbfs"]["min"] for r in rows
                 if isinstance(r.get("tone_present_dbfs"), dict) and r["tone_present_dbfs"]["min"] is not None]
    quiet_maxs = [r["quiet_dbfs"]["max"] for r in rows
                  if isinstance(r.get("quiet_dbfs"), dict) and r["quiet_dbfs"]["max"] is not None]
    margin = None
    if tone_mins and quiet_maxs:
        margin = round(min(tone_mins) - max(quiet_maxs), 2)
    return {
        "test": "TEST-BRG-007/008 calibration smoke (not scored)",
        "env_level": "E4-smoke",
        "case": "smoke",
        "smoke": True,
        "claims_pass": False,
        "verdict": "INFO",
        "note": "smoke numbers are calibration-only; never enter the acceptance table",
        "trials": rows,
        "margin": {
            "min_tone_present_dbfs": min(tone_mins) if tone_mins else None,
            "max_quiet_dbfs": max(quiet_maxs) if quiet_maxs else None,
            "worst_case_margin_db": margin,
            "frozen_threshold_dbfs": freeze["external_loopback_threshold_dbfs"],
        },
    }

def _v10(freeze):
    v10 = freeze.get("v10") if isinstance(freeze, dict) else None
    return v10 if isinstance(v10, dict) else DEFAULT_V10


def _checks_ok(checks):
    return all(c["ok"] for c in checks)


def _valid_sha256(text):
    return isinstance(text, str) and len(text) == 64 and \
        all(c in "0123456789abcdef" for c in text)


def tts_manifest_sha256(spec):
    """Independent digest of the frozen TTS playback text manifest (DEC-P6-010)."""
    texts = spec.get("text_manifest") if isinstance(spec.get("text_manifest"), list) else []
    fmt = spec.get("format") if isinstance(spec.get("format"), dict) else {}
    canonical = {
        "version": "brg-e4-tts-pcm-v1",
        "engine": spec.get("engine"),
        "voice_id": spec.get("voice_id"),
        "style": spec.get("style"),
        "format": [fmt.get("sample_rate"), fmt.get("channels"), fmt.get("format")],
        "sentence_gap_ms": spec.get("sentence_gap_ms"),
        "text_manifest": [[item.get("id"), item.get("text")] for item in texts
                          if isinstance(item, dict)],
    }
    raw = json.dumps(canonical, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    return hashlib.sha256(raw).hexdigest()


def _tts_material_checks(checks, v10, driver):
    """TTS playback material registration + synthesized PCM artifact checks."""
    tts = v10.get("tts_playback")
    if not isinstance(tts, dict):
        _base_checks(checks, "tts-playback-material-frozen", False, "missing v10.tts_playback")
        return
    fmt = tts.get("format") if isinstance(tts.get("format"), dict) else {}
    manifest = tts.get("text_manifest") if isinstance(tts.get("text_manifest"), list) else []
    manifest_ok = (
        isinstance(tts.get("recorded_at"), str) and bool(tts.get("recorded_at"))
        and tts.get("recorded_before_formal_data") is True
        and tts.get("source") == "tts" and tts.get("engine") == "ltvox"
        and fmt.get("sample_rate") == 48000 and fmt.get("channels") == 1
        and fmt.get("format") == "s16le" and len(manifest) > 0
        and tts.get("ready_metric") == "broadband_rms"
        and tts.get("silence_metric") == "broadband_rms"
        and _valid_sha256(tts.get("manifest_sha256"))
        and tts_manifest_sha256(tts) == tts.get("manifest_sha256")
    )
    _base_checks(checks, "tts-playback-material-frozen", manifest_ok,
                 f"texts={len(manifest)} manifest_sha256={tts.get('manifest_sha256')}")
    artifact = driver.get("playback_material_artifact")
    artifact = artifact if isinstance(artifact, dict) else {}
    artifact_fmt = artifact.get("format") if isinstance(artifact.get("format"), dict) else {}
    artifact_ok = (
        artifact.get("kind") == "tts_ltvox_pcm_s16le_48k_mono"
        and artifact.get("engine") == "ltvox"
        and _valid_sha256(artifact.get("sha256"))
        and isinstance(artifact.get("bytes"), int) and artifact["bytes"] > 0
        and isinstance(artifact.get("duration_ms"), int) and artifact["duration_ms"] > 0
        and artifact.get("manifest_sha256") == tts.get("manifest_sha256")
        and artifact.get("voice_id") == tts.get("voice_id")
        and artifact.get("style") == tts.get("style")
        and artifact_fmt.get("sample_rate") == 48000
        and artifact_fmt.get("channels") == 1
        and artifact_fmt.get("format") == "s16le"
    )
    _base_checks(checks, "tts-playback-artifact", artifact_ok,
                 f"pcm={artifact.get('path_basename')} bytes={artifact.get('bytes')} "
                 f"duration_ms={artifact.get('duration_ms')}")


def _tts_runtime_checks(checks, freeze, stats):
    """Per-run evidence that playback was the registered TTS PCM and the
    broadband-RMS READY baseline-relative criterion held (DEC-P6-010)."""
    tts = _v10(freeze).get("tts_playback")
    if not isinstance(tts, dict):
        return
    base = stats.get("rms_baseline_dbfs")
    ready_rms = stats.get("ready_rms_dbfs")
    delta = float(tts.get("ready_delta_db", 3.0))
    rms_ok = (
        isinstance(base, (int, float)) and math.isfinite(float(base))
        and isinstance(ready_rms, (int, float)) and math.isfinite(float(ready_rms))
        and float(ready_rms) >= float(base) + delta
    )
    _base_checks(
        checks, "playback-source-tts-pcm",
        stats.get("source") == "pcm"
        and stats.get("ready_metric") == "broadband_rms"
        and stats.get("silence_metric") == "broadband_rms",
        f"source={stats.get('source')} ready={stats.get('ready_metric')} "
        f"silence={stats.get('silence_metric')}")
    _base_checks(
        checks, "ready-rms-criterion",
        stats.get("ready") is True and rms_ok,
        f"baseline={base} ready_rms={ready_rms} delta={delta}dB")


def ledger_stats_file(path):
    """Streaming ledger audit (long 001/009 runs can exceed 700k rows)."""
    rows = 0
    prev_end = None
    violations = []
    summary_row = None
    for row in iter_jsonl(path):
        if "seq" in row and "end" in row:
            start = int(row["start"])
            end = int(row["end"])
            if end <= start:
                violations.append(f"row{rows}: end<=start")
            if prev_end is not None and start != prev_end:
                violations.append(f"row{rows}: cursor gap {prev_end}->{start}")
            prev_end = end
            rows += 1
        elif row.get("kind") == "cutoff_summary":
            summary_row = row
    return {
        "rows": rows,
        "last_end": prev_end,
        "cursor_violations": violations,
        "cutoff_summary": summary_row,
    }


def _artifact_meta(raw_dir, files, key):
    rel = (files or {}).get(key)
    if not rel:
        return None
    return file_meta(Path(raw_dir) / rel)


def _analyze_continuous_segment(raw_dir, seg, freeze, cumulative_start_s=0.0, bin_seconds=None,
                                simulation=False):
    """Analyze one continuous-playback harness segment (001 rounds / 009)."""
    raw_dir = Path(raw_dir)
    v10 = _v10(freeze)
    max_gap_limit_ms = float(v10["max_observation_gap_ms"])
    conv_timeout_ms = float(v10["convergence_timeout_ms"])
    checks = []
    out = {"id": seg.get("id"), "round": seg.get("round")}
    try:
        files = seg["files"]
        stats = load_json(raw_dir / files["stats"])
        obs_path = raw_dir / files["observations"]
        ledger_path = raw_dir / files["ledger"]
        loopback_meta = _artifact_meta(raw_dir, files, "loopback")
        wav_meta = _artifact_meta(raw_dir, files, "loopback_wav")
        artifacts_ok = True
    except Exception as exc:  # noqa: BLE001
        out["error"] = str(exc)
        _base_checks(checks, "artifacts-readable", False, str(exc))
        out["checks"] = checks
        out["ok"] = False
        return out
    _base_checks(checks, "artifacts-readable", artifacts_ok)

    start_ns = _int_or(stats.get("playback_started_ns"))
    accepted_ns = _int_or(stats.get("accepted_ns"))
    active_seconds = max(0.0, (accepted_ns - start_ns) / NS_PER_S) \
        if start_ns >= 0 and accepted_ns >= 0 else 0.0

    frames = 0
    first_t = None
    last_t = None
    observed_max_gap_ms = 0.0
    disc_frames = 0
    prestart_disc_frames = 0
    armed_ns = None
    playback_frames = 0
    converged_playback_frames = 0
    interrupts = 0
    auto_stops = 0
    reason_counts = {}
    interrupt_reason_counts = {}
    interrupt_events = []
    bin_stats = {}
    obs_error = None
    try:
        for row in iter_jsonl(obs_path):
            t = int(row.get("t_ns", 0))
            frames += 1
            if first_t is None:
                first_t = t
            if last_t is not None:
                gap_ms = (t - last_t) / NS_PER_MS
                if gap_ms > observed_max_gap_ms:
                    observed_max_gap_ms = gap_ms
            last_t = t
            if row.get("disc") is True:
                if start_ns >= 0 and t < start_ns:
                    # Simulation only: own-stream relink/initialization before
                    # the playback window is disclosed separately. Formal E4
                    # keeps DEC-P6-009 "capture discontinuity 0" literally
                    # (a pre-start disc also fails the check).
                    prestart_disc_frames += 1
                    if not simulation:
                        disc_frames += 1
                else:
                    disc_frames += 1
            health = row.get("health")
            if armed_ns is None and health == "CONVERGED" and row.get("state_after") == "ARMED":
                armed_ns = t
            reason = str(row.get("reason", "UNKNOWN"))
            is_int = row.get("interrupt") is True
            is_auto = row.get("auto_stop_triggered") is True
            if is_int:
                interrupts += 1
                interrupt_reason_counts[reason] = interrupt_reason_counts.get(reason, 0) + 1
            if is_auto:
                auto_stops += 1
            if start_ns <= t <= accepted_ns:
                playback_frames += 1
                if health == "CONVERGED":
                    converged_playback_frames += 1
                reason_counts[reason] = reason_counts.get(reason, 0) + 1
                if bin_seconds:
                    global_s = cumulative_start_s + (t - start_ns) / NS_PER_S
                    bin_index = int(global_s // float(bin_seconds))
                    entry = bin_stats.setdefault(bin_index, {
                        "interrupts": 0, "interrupt_reasons": {},
                        "reason_counts": {}, "playback_frames": 0,
                    })
                    entry["playback_frames"] += 1
                    entry["reason_counts"][reason] = entry["reason_counts"].get(reason, 0) + 1
                    if is_int:
                        entry["interrupts"] += 1
                        entry["interrupt_reasons"][reason] = \
                            entry["interrupt_reasons"].get(reason, 0) + 1
            if is_int:
                interrupt_events.append({
                    "t_ns": str(t),
                    "offset_seconds": round((t - start_ns) / NS_PER_S, 3),
                    "reason": reason,
                })
    except Exception as exc:  # noqa: BLE001
        obs_error = str(exc)

    ls = {"rows": 0, "cursor_violations": [], "cutoff_summary": None}
    ledger_error = None
    try:
        ls = ledger_stats_file(ledger_path)
    except Exception as exc:  # noqa: BLE001
        ledger_error = str(exc)

    _base_checks(checks, "stats-aec-apm", stats.get("aec") == v10.get("aec"),
                 f"aec={stats.get('aec')}")
    _tts_runtime_checks(checks, freeze, stats)
    _base_checks(checks, "harness-exit-zero", seg.get("harness_exit") == 0,
                 f"exit={seg.get('harness_exit')}")
    _base_checks(checks, "harness-exit-silence-confirmed",
                 stats.get("exit") == "silence_confirmed", f"exit={stats.get('exit')}")
    _base_checks(checks, "stop-accepted", stats.get("stop_accepted") is True)
    _base_checks(checks, "playback-window-positive",
                 start_ns >= 0 and accepted_ns > start_ns,
                 f"start={start_ns} accepted={accepted_ns}")
    _base_checks(checks, "loopback-frames-present",
                 loopback_meta is not None and loopback_meta.get("bytes", 0) > 0,
                 f"meta={loopback_meta}")
    _base_checks(checks, "loopback-wav-present",
                 wav_meta is not None and wav_meta.get("bytes", 0) > 44,
                 f"meta={wav_meta}")
    _base_checks(checks, "observation-readable", obs_error is None,
                 obs_error or f"frames={frames}")
    _base_checks(checks, "observation-frames-present", frames > 0 and playback_frames > 0,
                 f"frames={frames} playback={playback_frames}")
    _base_checks(checks, "observation-gap-within-limit",
                 observed_max_gap_ms <= max_gap_limit_ms,
                 f"max_gap={observed_max_gap_ms:.1f}ms limit={max_gap_limit_ms:.1f}ms")
    covers = (first_t is not None and last_t is not None and start_ns >= 0 and accepted_ns >= 0
              and first_t <= start_ns + int(1.0 * NS_PER_S)
              and last_t >= accepted_ns - int(0.1 * NS_PER_S))
    _base_checks(checks, "observation-covers-window", covers,
                 f"first={first_t} last={last_t} start={start_ns} accepted={accepted_ns}")
    _base_checks(checks, "observation-discontinuity-zero", disc_frames == 0,
                 f"disc={disc_frames} prestart_disc={prestart_disc_frames}")
    armed_after_ms = None
    if armed_ns is not None and start_ns >= 0:
        armed_after_ms = round((armed_ns - start_ns) / NS_PER_MS, 3)
    converged_ok = (armed_after_ms is not None and 0.0 <= armed_after_ms <= conv_timeout_ms)
    _base_checks(checks, "aec-converged-armed-within-timeout", converged_ok,
                 f"armed_after_ms={armed_after_ms} limit={conv_timeout_ms}ms")

    ledger_ok = ledger_error is None
    _base_checks(checks, "ledger-readable", ledger_ok, ledger_error or "")
    _base_checks(checks, "ledger-cursor-dense", not ls["cursor_violations"] and ls["rows"] > 0,
                 "; ".join(ls["cursor_violations"][:3]))
    submitted = _int_or(stats.get("submitted_frames"))
    written = _int_or(stats.get("written_frames"))
    stale = _int_or(stats.get("discarded_stale_frames"))
    unwritten = _int_or(stats.get("discarded_unwritten"))
    identity = submitted == written + stale + unwritten and submitted >= 0
    _base_checks(checks, "ledger-identity", identity,
                 f"submitted={submitted} written={written} stale={stale} unwritten={unwritten}")
    _base_checks(checks, "stats-ledger-identity-flag", stats.get("ledger_identity_ok") is True)
    _base_checks(checks, "written-frames-equal-ledger-rows", written == ls["rows"],
                 f"written={written} rows={ls['rows']}")
    _base_checks(checks, "ledger-overflow-zero", int(stats.get("ledger_overflow", 0)) == 0,
                 f"overflow={stats.get('ledger_overflow')}")
    cutoff = ls.get("cutoff_summary") or {}
    _base_checks(checks, "ledger-cutoff-summary",
                 isinstance(cutoff, dict) and cutoff.get("ledger_identity_ok") is True
                 and _int_or(cutoff.get("written_frames")) == written,
                 f"summary_written={cutoff.get('written_frames')}")

    stop_source = stats.get("stop_source", "")
    engine = stats.get("engine") if isinstance(stats.get("engine"), dict) else {}
    _base_checks(checks, "interrupts-equal-auto-stops", interrupts == auto_stops,
                 f"interrupts={interrupts} auto_stops={auto_stops}")
    _base_checks(checks, "engine-auto-stops-matches",
                 _int_or(engine.get("auto_stops")) == auto_stops,
                 f"engine={engine.get('auto_stops')} obs={auto_stops}")
    _base_checks(checks, "driver-stats-stop-source-consistent",
                 seg.get("stop_source") == stop_source,
                 f"driver={seg.get('stop_source')} stats={stop_source}")
    if auto_stops > 0:
        _base_checks(checks, "auto-stop-source", stop_source == "automatic_barge_in",
                     f"source={stop_source}")
    else:
        _base_checks(checks, "explicit-stop-source", stop_source != "automatic_barge_in",
                     f"source={stop_source}")

    out.update({
        "active_seconds": round(active_seconds, 3),
        "playback_started_ns": str(start_ns),
        "accepted_ns": str(accepted_ns),
        "stop_source": stop_source,
        "interrupts": interrupts,
        "auto_stops": auto_stops,
        "reason_counts": reason_counts,
        "interrupt_reason_counts": interrupt_reason_counts,
        "interrupt_events": interrupt_events,
        "frames": frames,
        "playback_frames": playback_frames,
        "max_gap_ms": round(observed_max_gap_ms, 3),
        "disc_frames": disc_frames,
        "prestart_disc_frames": prestart_disc_frames,
        "armed_after_ms": armed_after_ms,
        "converged_playback_fraction": (
            round(converged_playback_frames / playback_frames, 4) if playback_frames else None),
        "ledger_rows": ls["rows"],
        "loopback_wav": wav_meta,
        "checks": checks,
        "ok": _checks_ok(checks),
    })
    if bin_seconds:
        out["_bin_stats"] = bin_stats
    return out


def _merged_reason_counts(segments):
    merged = {}
    for seg in segments:
        for reason, count in seg.get("reason_counts", {}).items():
            merged[reason] = merged.get(reason, 0) + count
    return merged


def evaluate_001(driver, freeze, raw_dir, simulation=False):
    v10 = _v10(freeze)
    thr = v10["thresholds"].get("BRG-001", {})
    samples = v10["samples"].get("BRG-001", {})
    max_interruptions = float(thr.get("interruptions_per_10min_max", 1))
    target_rounds = int(samples.get("rounds", 3))
    round_seconds = float(samples.get("round_seconds", 600))
    checks = []
    _base_checks(checks, "freeze-recorded-before-formal-data",
                 bool(v10.get("recorded_at")) and v10.get("recorded_before_formal_data") is True)
    _tts_material_checks(checks, v10, driver)
    _base_checks(checks, "brg-001-threshold-not-widened",
                 max_interruptions == float(thr.get("proposed_interruptions_per_10min_max", 1))
                 and max_interruptions == 1.0,
                 f"frozen={max_interruptions}")
    _base_checks(checks, "sample-size-3x10min",
                 target_rounds == 3 and round_seconds == 600.0,
                 f"rounds={target_rounds} seconds={round_seconds}")

    driver_rounds = driver.get("rounds", [])
    _base_checks(checks, "round-count", len(driver_rounds) == target_rounds,
                 f"rounds={len(driver_rounds)} need={target_rounds}")
    rounds = []
    review_events = []
    total_interruptions = 0
    total_seconds = 0.0
    for index, drv_round in enumerate(driver_rounds, 1):
        segments = [ _analyze_continuous_segment(raw_dir, s, freeze, simulation=simulation)
                     for s in drv_round.get("segments", []) ]
        active_seconds = sum(s.get("active_seconds", 0.0) for s in segments)
        interruptions = sum(s.get("interrupts", 0) for s in segments)
        seg_ok = bool(segments) and all(s["ok"] for s in segments)
        duration_ok = active_seconds >= round_seconds - 1e-6
        count_ok = interruptions <= max_interruptions
        round_checks = []
        _base_checks(round_checks, "segments-valid", seg_ok,
                     "; ".join(s.get("id") or f"seg{i}" for i, s in enumerate(segments)
                               if not s["ok"]))
        _base_checks(round_checks, "active-seconds-ge-target", duration_ok,
                     f"active={active_seconds:.3f}s target={round_seconds}s")
        _base_checks(round_checks, "interruptions-le-max", count_ok,
                     f"interruptions={interruptions} max={max_interruptions}")
        round_ok = _checks_ok(round_checks)
        _base_checks(checks, f"round-{index}-valid", round_ok,
                     f"interruptions={interruptions} active={active_seconds:.1f}s")
        rate = (interruptions * 600.0 / active_seconds) if active_seconds > 0 else None
        rounds.append({
            "round": drv_round.get("round", index),
            "target_seconds": round_seconds,
            "active_seconds": round(active_seconds, 3),
            "segments": segments,
            "interruptions": interruptions,
            "interrupts_per_10min": round(rate, 3) if rate is not None else None,
            "interrupt_reason_counts": {
                r: c for s in segments for r, c in s.get("interrupt_reason_counts", {}).items()
            },
            "reason_counts": _merged_reason_counts(segments),
            "checks": round_checks,
            "ok": round_ok,
            "verdict": "PASS" if round_ok else "FAIL",
        })
        for seg in segments:
            if seg.get("interrupts", 0) > 0:
                review_events.append({
                    "round": index,
                    "segment": seg.get("id"),
                    "interrupt_events": seg.get("interrupt_events", []),
                    "loopback_wav": seg.get("loopback_wav"),
                })
        total_interruptions += interruptions
        total_seconds += active_seconds

    claims_pass = _checks_ok(checks) and all(r["ok"] for r in rounds)
    return {
        "test": "TEST-BRG-001",
        "env_level": "E4",
        "case": "001",
        "claims_pass": claims_pass,
        "frozen_at": v10.get("recorded_at"),
        "freeze_dec": v10.get("dec"),
        "thresholds": {"BRG-001": thr},
        "samples": samples,
        "measurement": {
            "aec": v10.get("aec"),
            "convergence_timeout_ms": v10.get("convergence_timeout_ms"),
            "max_observation_gap_ms": v10.get("max_observation_gap_ms"),
            "playback_material": samples.get("playback_material"),
            "restart_segment_on_auto_stop": samples.get("restart_segment_on_auto_stop"),
        },
        "rounds": rounds,
        "totals": {
            "total_interruptions": total_interruptions,
            "total_active_seconds": round(total_seconds, 3),
            "note": "per-round verdict is 0/1 within each independent 10 min round; "
                    "cross-round numbers are informational only",
        },
        "manual_review": {
            "status": "pending_owner",
            "note": "负责人按 docs/23 对误打断事件全量听回采录音复核，其余按 >=10% 抽听并签名；脚本不代签",
            "events": review_events,
        },
        "checks": checks,
        "verdict": "PASS" if claims_pass else "FAIL",
    }


def _analyze_speech_trial(raw_dir, trial, freeze, simulation=False):
    """One near-end speech stimulus trial (TEST-BRG-002 / TEST-BRG-010)."""
    raw_dir = Path(raw_dir)
    v10 = _v10(freeze)
    stim = v10.get("stimulus", {})
    baseline_ms = float(stim.get("baseline_ms", 1000))
    delta_db = float(stim.get("present_delta_db", 3.0))
    tail_ms = float(stim.get("window_tail_ms", 350))
    checks = []
    out = {
        "id": trial.get("id"),
        "item_id": trial.get("item_id"),
        "take": trial.get("take"),
        "subset": trial.get("subset"),
    }
    for key in ("sentence_id", "volume", "distance_m", "cell_index", "schedule_index"):
        if key in trial:
            out[key] = trial[key]
    try:
        files = trial["files"]
        stats = load_json(raw_dir / files["stats"])
        observations = load_jsonl(raw_dir / files["observations"])
        loopback = load_jsonl(raw_dir / files["loopback"])
        ledger_path = raw_dir / files["ledger"]
        wav_meta = _artifact_meta(raw_dir, files, "loopback_wav")
        readable = True
    except Exception as exc:  # noqa: BLE001
        out["error"] = str(exc)
        _base_checks(checks, "artifacts-readable", False, str(exc))
        out["checks"] = checks
        out["ok"] = False
        out["detected"] = False
        out["missed"] = True
        return out
    _base_checks(checks, "artifacts-readable", readable)

    clip = trial.get("clip") if isinstance(trial.get("clip"), dict) else {}
    # E3 simulation accepts only simulation corpus takes (synthetic=true); the
    # formal E4 path still requires recorded human takes (synthetic=false).
    synthetic_ok = ((clip.get("synthetic") is True) if simulation
                    else (clip.get("synthetic") is False))
    clip_ok = (
        isinstance(clip.get("file"), str) and bool(clip["file"])
        and _valid_sha256(clip.get("sha256"))
        and isinstance(clip.get("duration_ms"), int) and clip["duration_ms"] >= 1
        and synthetic_ok
    )
    _base_checks(checks, "clip-metadata-valid", clip_ok,
                 f"{clip.get('file')} synthetic={clip.get('synthetic')}")
    _base_checks(checks, "trial-subset-barge-true", trial.get("subset") == "barge-true",
                 str(trial.get("subset")))
    onset_ns = _int_or(trial.get("onset_annotation_ns"))
    clip_end_ns = _int_or(trial.get("clip_end_annotation_ns"))
    _base_checks(checks, "annotation-timestamps-valid",
                 onset_ns > 0 and clip_end_ns > onset_ns,
                 f"onset={onset_ns} clip_end={clip_end_ns}")
    _base_checks(checks, "harness-exit-zero", trial.get("harness_exit") == 0,
                 f"exit={trial.get('harness_exit')}")
    pw_play_exit = trial.get("pw_play_exit") if isinstance(trial.get("pw_play_exit"), dict) else {}
    _base_checks(checks, "pw-play-exit-zero", pw_play_exit.get("code") == 0,
                 f"exit={pw_play_exit.get('code')}")
    _base_checks(checks, "harness-exit-silence-confirmed",
                 stats.get("exit") == "silence_confirmed", f"exit={stats.get('exit')}")
    _base_checks(checks, "stop-accepted", stats.get("stop_accepted") is True)
    _base_checks(checks, "stats-aec-apm", stats.get("aec") == v10.get("aec"),
                 f"aec={stats.get('aec')}")
    _tts_runtime_checks(checks, freeze, stats)
    _base_checks(checks, "loopback-wav-present",
                 wav_meta is not None and wav_meta.get("bytes", 0) > 44,
                 f"bytes={(wav_meta or {}).get('bytes')}")
    _base_checks(checks, "loopback-frames-present", len(loopback) >= 10,
                 f"frames={len(loopback)}")

    # Pre-stimulus precondition: gate ARMED + AEC CONVERGED at the last frame
    # before the annotation.
    pre = [o for o in observations if int(o.get("t_ns", 0)) <= onset_ns]
    pre_last = pre[-1] if pre else None
    armed_before = (
        pre_last is not None
        and pre_last.get("health") == "CONVERGED"
        and pre_last.get("state_after") == "ARMED"
    )
    _base_checks(checks, "armed-converged-before-stimulus", armed_before,
                 f"state={pre_last.get('state_after') if pre_last else None} "
                 f"health={pre_last.get('health') if pre_last else None}")

    # External-loopback acoustic onset: first 10 ms frame whose broadband RMS
    # rises above the pre-onset baseline by the frozen delta.
    baseline_ns = int(baseline_ms * NS_PER_MS)
    window_end_ns = clip_end_ns + int(tail_ms * NS_PER_MS) if clip_end_ns > 0 else -1
    baseline_vals = []
    for row in loopback:
        t = int(row.get("t_ns", 0))
        if onset_ns - baseline_ns <= t < onset_ns and row.get("disc") is not True:
            try:
                baseline_vals.append(float(row["rms_dbfs"]))
            except (KeyError, TypeError, ValueError, OverflowError):
                continue
    baseline_db = asr_metrics.percentile(baseline_vals, 50) if baseline_vals else None
    _base_checks(checks, "loopback-baseline-present", len(baseline_vals) >= 10,
                 f"frames={len(baseline_vals)}")
    acoustic_onset_ns = None
    stimulus_peak_db = None
    if baseline_db is not None and onset_ns > 0:
        threshold_db = baseline_db + delta_db
        for row in loopback:
            t = int(row.get("t_ns", 0))
            if t < onset_ns or t > window_end_ns or row.get("disc") is True:
                continue
            try:
                rms = float(row["rms_dbfs"])
            except (KeyError, TypeError, ValueError, OverflowError):
                continue
            if stimulus_peak_db is None or rms > stimulus_peak_db:
                stimulus_peak_db = rms
            if acoustic_onset_ns is None and rms >= threshold_db:
                acoustic_onset_ns = t
    stimulus_observed = acoustic_onset_ns is not None
    _base_checks(checks, "stimulus-acoustically-observed", stimulus_observed,
                 f"baseline={baseline_db} peak={stimulus_peak_db} delta={delta_db}dB")

    search_from = acoustic_onset_ns if stimulus_observed else onset_ns
    candidate_t = None
    if search_from is not None and window_end_ns > search_from:
        for row in observations:
            t = int(row.get("t_ns", 0))
            if search_from <= t <= window_end_ns and row.get("state_after") == "CANDIDATE":
                candidate_t = t
                break
    detected = candidate_t is not None
    detection_latency_ms = None
    if detected and stimulus_observed:
        detection_latency_ms = round((candidate_t - acoustic_onset_ns) / NS_PER_MS, 3)

    interrupt_t = None
    auto_stop_frames = 0
    for row in observations:
        if row.get("auto_stop_triggered") is True:
            auto_stop_frames += 1
        if interrupt_t is None and (row.get("interrupt") is True
                                    or row.get("auto_stop_triggered") is True):
            interrupt_t = int(row.get("t_ns", 0))
    interrupt_triggered = interrupt_t is not None
    interrupt_latency_ms = None
    if interrupt_triggered and stimulus_observed:
        interrupt_latency_ms = round((interrupt_t - acoustic_onset_ns) / NS_PER_MS, 3)

    ls = {"rows": 0, "cursor_violations": [], "cutoff_summary": None}
    ledger_error = None
    try:
        ls = ledger_stats_file(ledger_path)
    except Exception as exc:  # noqa: BLE001
        ledger_error = str(exc)
    _base_checks(checks, "ledger-readable", ledger_error is None, ledger_error or "")
    _base_checks(checks, "ledger-cursor-dense",
                 not ls["cursor_violations"] and ls["rows"] > 0,
                 "; ".join(ls["cursor_violations"][:3]))
    submitted = _int_or(stats.get("submitted_frames"))
    written = _int_or(stats.get("written_frames"))
    stale = _int_or(stats.get("discarded_stale_frames"))
    unwritten = _int_or(stats.get("discarded_unwritten"))
    identity = submitted == written + stale + unwritten and submitted >= 0
    _base_checks(checks, "ledger-identity", identity,
                 f"submitted={submitted} written={written} stale={stale} unwritten={unwritten}")
    _base_checks(checks, "written-frames-equal-ledger-rows", written == ls["rows"],
                 f"written={written} rows={ls['rows']}")
    _base_checks(checks, "ledger-overflow-zero", int(stats.get("ledger_overflow", 0)) == 0)
    engine = stats.get("engine") if isinstance(stats.get("engine"), dict) else {}
    _base_checks(checks, "auto-stop-count-consistent",
                 _int_or(engine.get("auto_stops")) == auto_stop_frames,
                 f"engine={engine.get('auto_stops')} obs={auto_stop_frames}")

    out.update({
        "detected": detected,
        "missed": not detected,
        "detection_latency_ms": detection_latency_ms,
        "candidate_t_ns": str(candidate_t) if candidate_t is not None else None,
        "stimulus_observed": stimulus_observed,
        "acoustic_onset_ns": str(acoustic_onset_ns) if acoustic_onset_ns is not None else None,
        "baseline_rms_dbfs": round(baseline_db, 3) if baseline_db is not None else None,
        "stimulus_peak_rms_dbfs": round(stimulus_peak_db, 3) if stimulus_peak_db is not None else None,
        "interrupt_triggered": interrupt_triggered,
        "interrupt_latency_ms": interrupt_latency_ms,
        "loopback_wav": wav_meta,
        "ledger_rows": ls["rows"],
        "failed_checks": [c["name"] for c in checks if not c["ok"]],
        "checks": checks,
        "ok": _checks_ok(checks),
    })
    return out


def evaluate_002(driver, freeze, raw_dir, simulation=False):
    v10 = _v10(freeze)
    thr = v10["thresholds"].get("BRG-002", {})
    samples = v10["samples"].get("BRG-002", {})
    miss_rate_max = float(thr.get("miss_rate_max", 0.10))
    p95_max = float(thr.get("p95_ms_max", 300.0))
    required = int(samples.get("interruptions", 50))
    min_gap_s = float(samples.get("min_gap_seconds", 5.0))
    schedule = samples.get("schedule", [])
    checks = []
    _base_checks(checks, "freeze-recorded-before-formal-data",
                 bool(v10.get("recorded_at")) and v10.get("recorded_before_formal_data") is True)
    _tts_material_checks(checks, v10, driver)
    _base_checks(checks, "brg-002-thresholds-not-widened",
                 miss_rate_max == float(thr.get("proposed_miss_rate_max", 0.10))
                 and p95_max == float(thr.get("proposed_p95_ms_max", 300.0))
                 and miss_rate_max == 0.10 and p95_max == 300.0,
                 f"miss_rate_max={miss_rate_max} p95_max={p95_max}")
    _base_checks(checks, "sample-size-50",
                 required == 50 and len(schedule) == 50
                 and len({(x.get("id"), x.get("take")) for x in schedule}) == 50,
                 f"required={required} schedule={len(schedule)}")

    trials = driver.get("trials", [])
    _base_checks(checks, "trial-count",
                 len(trials) == required and len(trials) == len(schedule),
                 f"trials={len(trials)} need={required}")
    schedule_ok = len(trials) == len(schedule)
    if schedule_ok:
        for index, trial in enumerate(trials):
            slot = schedule[index]
            if trial.get("item_id") != slot.get("id") or trial.get("take") != slot.get("take"):
                schedule_ok = False
                break
    _base_checks(checks, "schedule-matches-freeze", schedule_ok)

    if simulation:
        _base_checks(checks, "takes-manifest-simulation",
                     driver.get("takes_manifest_kind") == "simulation",
                     f"kind={driver.get('takes_manifest_kind')!r}")
    analyzed = [_analyze_speech_trial(raw_dir, trial, freeze, simulation=simulation)
                for trial in trials]
    valid_count = sum(1 for a in analyzed if a.get("ok"))
    _base_checks(checks, "all-trials-valid", valid_count == len(analyzed) and len(analyzed) == required,
                 f"valid={valid_count}/{len(analyzed)}")
    for trial in analyzed:
        if not trial.get("ok"):
            _base_checks(checks, f"trial-{trial.get('id')}-valid", False,
                         ",".join(trial.get("failed_checks", [])))

    # Inter-stimulus gap >= 5 s (previous sentence end -> next onset).
    gap_ok = len(trials) >= 2
    min_gap_seen = None
    if gap_ok:
        for prev, cur in zip(trials, trials[1:]):
            prev_end = _int_or(prev.get("clip_end_annotation_ns"), 0)
            cur_onset = _int_or(cur.get("onset_annotation_ns"), 0)
            gap_s = (cur_onset - prev_end) / NS_PER_S
            if min_gap_seen is None or gap_s < min_gap_seen:
                min_gap_seen = gap_s
            if gap_s < min_gap_s:
                gap_ok = False
                break
    _base_checks(checks, "inter-trial-gap-ge-5s", gap_ok,
                 f"min_gap_s={min_gap_seen}")

    n = len(analyzed)
    missed = sum(1 for a in analyzed if not a.get("detected"))
    miss_rate = (missed / n) if n else None
    latencies = [a["detection_latency_ms"] for a in analyzed
                 if a.get("detected") and a.get("detection_latency_ms") is not None]
    latency_stats = summarize(latencies)
    interrupt_latencies = [a["interrupt_latency_ms"] for a in analyzed
                           if a.get("interrupt_triggered") and a.get("interrupt_latency_ms") is not None]
    _base_checks(checks, "miss-rate-le-10pct",
                 miss_rate is not None and miss_rate <= miss_rate_max + 1e-12,
                 f"missed={missed}/{n} rate={miss_rate}")
    _base_checks(checks, "detection-p95-le-300ms",
                 latency_stats["p95"] is not None and latency_stats["p95"] <= p95_max,
                 f"p95={latency_stats['p95']}ms <= {p95_max}ms")

    missed_trials = [a for a in analyzed if not a.get("detected")]
    sample_size = max(1, int(math.ceil(len(analyzed) * float(v10.get("manual_review_fraction", 0.10)))))
    worst = sorted([a for a in analyzed if a.get("detected") and a.get("detection_latency_ms") is not None],
                   key=lambda a: a["detection_latency_ms"], reverse=True)[:sample_size]
    review_ids = {a["id"] for a in missed_trials} | {a["id"] for a in worst}
    review_sample = [
        {
            "trial_id": a.get("id"), "item_id": a.get("item_id"), "take": a.get("take"),
            "detected": a.get("detected"), "latency_ms": a.get("detection_latency_ms"),
            "loopback_wav": a.get("loopback_wav"),
        }
        for a in analyzed if a.get("id") in review_ids
    ]
    claims_pass = _checks_ok(checks)
    return {
        "test": "TEST-BRG-002",
        "env_level": "E4",
        "case": "002",
        "claims_pass": claims_pass,
        "frozen_at": v10.get("recorded_at"),
        "freeze_dec": v10.get("dec"),
        "thresholds": {"BRG-002": thr},
        "samples": {"interruptions": required, "min_gap_seconds": min_gap_s},
        "measurement": {
            "aec": v10.get("aec"),
            "stimulus": stim_measurement(v10),
            "onset_definition": "external-loopback broadband RMS rise >= frozen delta over "
                                "pre-onset baseline -> first CANDIDATE frame",
            "miss_definition": "no CANDIDATE frame within clip end + frozen tail",
        },
        "n_trials": n,
        "valid_trials": valid_count,
        "detected": n - missed,
        "missed": missed,
        "miss_rate": round(miss_rate, 4) if miss_rate is not None else None,
        "detection_latency_ms": latency_stats,
        "interrupt_triggered_count": sum(1 for a in analyzed if a.get("interrupt_triggered")),
        "interrupt_latency_ms": summarize(interrupt_latencies),
        "manual_review": {
            "status": "pending_owner",
            "note": "负责人对漏检事件全量听回采录音复核，其余按 >=10%（含最慢例）抽听并签名；脚本不代签",
            "sample": review_sample,
        },
        "trials": analyzed,
        "checks": checks,
        "verdict": "PASS" if claims_pass else "FAIL",
    }


def stim_measurement(v10):
    stim = v10.get("stimulus", {})
    return {
        "baseline_ms": stim.get("baseline_ms"),
        "present_delta_db": stim.get("present_delta_db"),
        "window_tail_ms": stim.get("window_tail_ms"),
        "metric": "external-loopback 10 ms broadband RMS dBFS vs pre-onset baseline p50",
    }


def _global_offset(t_ns, timeline, total_seconds):
    for start_ns, end_ns, cum_start in timeline:
        if start_ns <= t_ns <= end_ns:
            return cum_start + (t_ns - start_ns) / NS_PER_S
    if timeline and t_ns < timeline[0][0]:
        return 0.0
    for start_ns, _end, cum_start in timeline:
        if t_ns < start_ns:
            return cum_start
    return total_seconds


def evaluate_009(driver, freeze, raw_dir, simulation=False):
    v10 = _v10(freeze)
    samples = v10["samples"].get("BRG-009", {})
    thresholds = v10["thresholds"].get("BRG-009", {})
    min_seconds = float(samples.get("min_playback_seconds", 7200))
    bin_seconds = float(samples.get("bin_seconds", 1800))
    allowed_subsets = set(samples.get("interference_subsets", ["barge-nonvoice", "barge-bg"]))
    interference_items = int(samples.get("interference_items", 20))
    interference_take = samples.get("interference_take", "take01")
    min_loop_rounds = int(samples.get("min_loop_rounds", 1))
    checks = []
    _base_checks(checks, "freeze-recorded-before-formal-data",
                 bool(v10.get("recorded_at")) and v10.get("recorded_before_formal_data") is True)
    _tts_material_checks(checks, v10, driver)
    _base_checks(checks, "brg-009-report-only-no-threshold",
                 thresholds.get("report_only") is True and thresholds.get("pass_threshold") is None)
    _base_checks(checks, "sample-size-ge-2h-30min-bins",
                 min_seconds >= 7200.0 and bin_seconds == 1800.0
                 and interference_items == 20,
                 f"min_seconds={min_seconds} bin_seconds={bin_seconds}")

    driver_segments = driver.get("segments", [])
    _base_checks(checks, "segments-present", len(driver_segments) >= 1,
                 f"segments={len(driver_segments)}")
    segments = []
    timeline = []
    cumulative = 0.0
    merged_bins = {}
    interrupt_events = []
    for drv_seg in driver_segments:
        seg = _analyze_continuous_segment(raw_dir, drv_seg, freeze,
                                          cumulative_start_s=cumulative,
                                          bin_seconds=bin_seconds,
                                          simulation=simulation)
        seg_bins = seg.pop("_bin_stats", {})
        for bin_index, entry in seg_bins.items():
            target = merged_bins.setdefault(bin_index, {
                "interrupts": 0, "interrupt_reasons": {},
                "reason_counts": {}, "playback_frames": 0,
            })
            target["interrupts"] += entry["interrupts"]
            target["playback_frames"] += entry["playback_frames"]
            for reason, count in entry["interrupt_reasons"].items():
                target["interrupt_reasons"][reason] = target["interrupt_reasons"].get(reason, 0) + count
            for reason, count in entry["reason_counts"].items():
                target["reason_counts"][reason] = target["reason_counts"].get(reason, 0) + count
        start_ns = _int_or(seg.get("playback_started_ns"), -1)
        end_ns = _int_or(seg.get("accepted_ns"), -1)
        active = float(seg.get("active_seconds", 0.0))
        if start_ns >= 0 and end_ns > start_ns:
            timeline.append((start_ns, end_ns, cumulative))
        for event in seg.get("interrupt_events", []):
            global_s = cumulative + float(event.get("offset_seconds", 0.0))
            interrupt_events.append({
                "segment": seg.get("id"),
                "global_seconds": round(global_s, 3),
                "bin": int(global_s // bin_seconds) + 1 if bin_seconds else None,
                "reason": event.get("reason"),
                "t_ns": event.get("t_ns"),
            })
        cumulative += active
        segments.append(seg)

    total_seconds = sum(float(s.get("active_seconds", 0.0)) for s in segments)
    playback_hours = total_seconds / 3600.0 if total_seconds > 0 else 0.0
    total_interrupts = sum(int(s.get("interrupts", 0)) for s in segments)
    total_auto_stops = sum(int(s.get("auto_stops", 0)) for s in segments)
    reason_counts = _merged_reason_counts(segments)

    clips = driver.get("clips", [])
    expected_items = {f"barge-nonvoice-{i:02d}" for i in range(1, 11)} \
        | {f"barge-bg-{i:02d}" for i in range(1, 11)}
    clip_errors = []
    played_items = set()
    by_round = {}
    for clip in clips:
        subset = clip.get("subset")
        item = clip.get("item_id")
        if subset not in allowed_subsets:
            clip_errors.append(f"{item}: disallowed subset {subset}")
        elif subset == "barge-nonvoice" and not str(item).startswith("barge-nonvoice-"):
            clip_errors.append(f"{item}: subset/id mismatch")
        elif subset == "barge-bg" and not str(item).startswith("barge-bg-"):
            clip_errors.append(f"{item}: subset/id mismatch")
        if item in expected_items:
            played_items.add(item)
        if clip.get("take") != interference_take:
            clip_errors.append(f"{item}: take {clip.get('take')} != {interference_take}")
        meta = clip.get("clip") if isinstance(clip.get("clip"), dict) else {}
        synthetic_ok = ((meta.get("synthetic") is True) if simulation
                        else (meta.get("synthetic") is False))
        if not (_valid_sha256(meta.get("sha256"))
                and isinstance(meta.get("duration_ms"), int) and meta["duration_ms"] >= 1
                and synthetic_ok):
            clip_errors.append(f"{item}: bad clip metadata")
        if (clip.get("pw_play_exit") or {}).get("code") != 0:
            clip_errors.append(f"{item}: pw-play exit {clip.get('pw_play_exit')}")
        by_round.setdefault(clip.get("loop_round"), []).append(clip)
    if simulation:
        _base_checks(checks, "takes-manifest-simulation",
                     driver.get("takes_manifest_kind") == "simulation",
                     f"kind={driver.get('takes_manifest_kind')!r}")
    _base_checks(checks, "interference-clips-valid", not clip_errors,
                 "; ".join(clip_errors[:3]))
    _base_checks(checks, "interference-items-all-covered",
                 played_items >= expected_items if len(expected_items) == interference_items else False,
                 f"covered={len(played_items)}/{len(expected_items)}")
    full_rounds = sum(1 for entries in by_round.values()
                      if {c.get("item_id") for c in entries} >= expected_items)
    _base_checks(checks, "interference-loop-rounds", full_rounds >= min_loop_rounds,
                 f"full_rounds={full_rounds} min={min_loop_rounds}")

    _base_checks(checks, "target-seconds-ge-2h",
                 float(driver.get("target_seconds", 0)) >= min_seconds,
                 f"target={driver.get('target_seconds')} min={min_seconds}")
    _base_checks(checks, "total-playback-ge-2h",
                 total_seconds >= min_seconds - 1e-6,
                 f"total={total_seconds:.3f}s min={min_seconds}s")
    _base_checks(checks, "all-segments-valid",
                 bool(segments) and all(s.get("ok") for s in segments),
                 "; ".join(str(s.get("id")) for s in segments if not s.get("ok")))

    bin_count = max(1, int(math.ceil(total_seconds / bin_seconds))) if bin_seconds else 1
    bins = []
    for i in range(bin_count):
        lo = i * bin_seconds
        hi = min((i + 1) * bin_seconds, total_seconds)
        entry = merged_bins.get(i, {"interrupts": 0, "interrupt_reasons": {},
                                    "reason_counts": {}, "playback_frames": 0})
        playback_overlap = 0.0
        seg_count = 0
        offset = 0.0
        for seg in segments:
            seg_active = float(seg.get("active_seconds", 0.0))
            seg_lo, seg_hi = offset, offset + seg_active
            overlap = max(0.0, min(seg_hi, hi) - max(seg_lo, lo))
            if overlap > 1e-9:
                playback_overlap += overlap
                seg_count += 1
            offset = seg_hi
        bins.append({
            "bin": i + 1,
            "from_seconds": round(lo, 3),
            "to_seconds": round(hi, 3),
            "playback_seconds": round(playback_overlap, 3),
            "playback_segments": seg_count,
            "interrupts": entry["interrupts"],
            "interrupt_reasons": entry["interrupt_reasons"],
            "reason_counts": entry["reason_counts"],
            "interference_clips": 0,
            "interference_loop_rounds_completed": 0,
        })

    def bin_of(global_s):
        if not bin_seconds:
            return 0
        return min(bin_count - 1, max(0, int(global_s // bin_seconds)))

    clip_entries = []
    for clip in clips:
        play_ns = _int_or(clip.get("play_annotation_ns"), -1)
        global_s = _global_offset(play_ns, timeline, total_seconds) if play_ns >= 0 else 0.0
        b = bin_of(global_s)
        bins[b]["interference_clips"] += 1
        clip_entries.append({
            "item_id": clip.get("item_id"), "subset": clip.get("subset"),
            "take": clip.get("take"), "loop_round": clip.get("loop_round"),
            "global_seconds": round(global_s, 3), "bin": b + 1,
        })
    for round_no, entries in by_round.items():
        if not entries:
            continue
        last = max(entries, key=lambda c: c.get("index_in_round", 0))
        if {c.get("item_id") for c in entries} >= expected_items:
            play_ns = _int_or(last.get("clip_end_annotation_ns"), _int_or(last.get("play_annotation_ns"), -1))
            global_s = _global_offset(play_ns, timeline, total_seconds) if play_ns >= 0 else total_seconds
            bins[bin_of(global_s)]["interference_loop_rounds_completed"] += 1

    interrupts_per_hour = (total_interrupts / playback_hours) if playback_hours > 0 else None
    report_complete = _checks_ok(checks)
    interruption_review = sorted(interrupt_events, key=lambda e: e["global_seconds"])
    return {
        "test": "TEST-BRG-009",
        "env_level": "E4",
        "case": "009",
        "claims_pass": False,
        "report_complete": report_complete,
        "frozen_at": v10.get("recorded_at"),
        "freeze_dec": v10.get("dec"),
        "thresholds": {"BRG-009": thresholds},
        "samples": {
            "min_playback_seconds": min_seconds, "bin_seconds": bin_seconds,
            "interference_items": interference_items,
            "interference_subsets": sorted(allowed_subsets),
            "interference_take": interference_take,
            "min_loop_rounds": min_loop_rounds,
        },
        "measurement": {
            "aec": v10.get("aec"),
            "note": "statistical report only (no PASS threshold, docs/23): per 30 min bins "
                    "plus count/hour and sample size; independent of TEST-BRG-001",
        },
        "target_seconds": driver.get("target_seconds"),
        "discarded_attempts": driver.get("discarded_attempts", []),
        "total_playback_seconds": round(total_seconds, 3),
        "playback_hours": round(playback_hours, 4),
        "total_interrupts": total_interrupts,
        "total_auto_stops": total_auto_stops,
        "interrupts_per_hour": round(interrupts_per_hour, 4) if interrupts_per_hour is not None else None,
        "reason_counts": reason_counts,
        "interrupt_events": interruption_review,
        "bins": bins,
        "loop_rounds": full_rounds,
        "partial_loop_rounds": sum(1 for entries in by_round.values()
                                   if {c.get("item_id") for c in entries} < expected_items),
        "clips_played": len(clips),
        "clips_by_bin": clip_entries,
        "segments": segments,
        "checks": checks,
        "manual_review": {
            "status": "pending_owner",
            "note": "负责人对全部 interrupt 事件听回采录音复核，干扰片段按 >=10% 抽听并签名；脚本不代签",
            "interrupt_events": interruption_review,
        },
        "verdict": "REPORT" if report_complete else "INCOMPLETE",
    }


def evaluate_010(driver, freeze, raw_dir, simulation=False):
    v10 = _v10(freeze)
    samples = v10["samples"].get("BRG-010", {})
    thresholds = v10["thresholds"].get("BRG-010", {})
    sentences = list(samples.get("sentences", []))
    conditions = list(samples.get("conditions", []))
    cells_total = int(samples.get("cells_total", 60))
    expected = {
        (sentence, cond.get("volume"), round(float(cond.get("distance_m", 0.0)), 3),
         cond.get("take"))
        for sentence in sentences for cond in conditions
    }
    checks = []
    _base_checks(checks, "freeze-recorded-before-formal-data",
                 bool(v10.get("recorded_at")) and v10.get("recorded_before_formal_data") is True)
    _tts_material_checks(checks, v10, driver)
    _base_checks(checks, "brg-010-report-only-no-threshold",
                 thresholds.get("report_only") is True and thresholds.get("pass_threshold") is None)
    _base_checks(checks, "sample-size-3x2x10-60",
                 len(sentences) == 10 and len(conditions) == 6 and cells_total == 60
                 and len(expected) == 60,
                 f"sentences={len(sentences)} conditions={len(conditions)} cells={cells_total}")

    cells = driver.get("cells", [])
    actual = sorted(
        (c.get("sentence_id"), c.get("volume"), round(float(c.get("distance_m", 0.0)), 3),
         c.get("take"))
        for c in cells
    )
    matrix_ok = len(cells) == cells_total and actual == sorted(expected)
    _base_checks(checks, "cell-count-and-matrix", matrix_ok,
                 f"cells={len(cells)} expected={cells_total}")

    spl_map = {}
    spl = driver.get("spl") if isinstance(driver.get("spl"), dict) else {}
    for entry in spl.get("conditions", []) if isinstance(spl.get("conditions"), list) else []:
        try:
            spl_db = float(entry.get("spl_db"))
        except (TypeError, ValueError, OverflowError):
            continue
        if math.isfinite(spl_db):
            spl_map[(entry.get("volume"), round(float(entry.get("distance_m", 0.0)), 3))] = spl_db
    expected_conditions = {(c.get("volume"), round(float(c.get("distance_m", 0.0)), 3))
                           for c in conditions}
    spl_ok = spl_map.keys() >= expected_conditions if samples.get("spl_required", True) else True
    _base_checks(checks, "spl-registered-all-conditions", spl_ok,
                 f"registered={len(spl_map)} need={len(expected_conditions)}")
    if simulation:
        _base_checks(checks, "takes-manifest-simulation",
                     driver.get("takes_manifest_kind") == "simulation",
                     f"kind={driver.get('takes_manifest_kind')!r}")
        _base_checks(checks, "spl-simulation-marked",
                     isinstance(spl, dict) and spl.get("simulation") is True
                     and spl.get("formal_e4") is False,
                     f"simulation={spl.get('simulation') if isinstance(spl, dict) else None} "
                     f"formal_e4={spl.get('formal_e4') if isinstance(spl, dict) else None}")

    analyzed = [_analyze_speech_trial(raw_dir, cell, freeze, simulation=simulation)
                for cell in cells]
    valid_cells = sum(1 for a in analyzed if a.get("ok"))
    _base_checks(checks, "all-cells-valid",
                 valid_cells == len(analyzed) and len(analyzed) == cells_total,
                 f"valid={valid_cells}/{len(analyzed)}")

    matrix = []
    for cell in analyzed:
        key = (cell.get("volume"), round(float(cell.get("distance_m", 0.0)), 3))
        matrix.append({
            "cell_index": cell.get("cell_index"),
            "sentence_id": cell.get("sentence_id"),
            "volume": cell.get("volume"),
            "distance_m": round(float(cell.get("distance_m", 0.0)), 3),
            "take": cell.get("take"),
            "spl_db": spl_map.get(key),
            "detected": cell.get("detected"),
            "detection_latency_ms": cell.get("detection_latency_ms"),
            "stimulus_observed": cell.get("stimulus_observed"),
            "interrupt_triggered": cell.get("interrupt_triggered"),
            "ok": cell.get("ok"),
            "failed_checks": cell.get("failed_checks", []),
            "loopback_wav": cell.get("loopback_wav"),
        })

    def group_stats(getter, keys):
        result = {}
        for key in keys:
            members = [c for c in analyzed if getter(c) == key]
            values = [c["detection_latency_ms"] for c in members
                      if c.get("detected") and c.get("detection_latency_ms") is not None]
            missed = sum(1 for c in members if not c.get("detected"))
            result[str(key)] = {
                "total": len(members),
                "valid": sum(1 for c in members if c.get("ok")),
                "detected": len(members) - missed,
                "missed": missed,
                "miss_rate": round(missed / len(members), 4) if members else None,
                "detection_latency_ms": summarize(values),
            }
        return result

    volumes = list(samples.get("volume_levels", []))
    distances = [round(float(d), 3) for d in samples.get("distances_m", [])]
    per_volume = group_stats(lambda c: c.get("volume"), volumes)
    per_distance = {str(d): v for d, v in group_stats(
        lambda c: round(float(c.get("distance_m", 0.0)), 3), distances).items()}

    total_cells = len(analyzed)
    missed = sum(1 for c in analyzed if not c.get("detected"))
    latencies = [c["detection_latency_ms"] for c in analyzed
                 if c.get("detected") and c.get("detection_latency_ms") is not None]
    missed_cells = [m for m in matrix if not m["detected"]]
    sample_size = max(1, int(math.ceil(total_cells * float(v10.get("manual_review_fraction", 0.10)))))
    slowest = sorted([m for m in matrix if m["detected"] and m["detection_latency_ms"] is not None],
                     key=lambda m: m["detection_latency_ms"], reverse=True)[:sample_size]
    review_ids = {m["cell_index"] for m in missed_cells} | {m["cell_index"] for m in slowest}
    reply_complete = _checks_ok(checks)
    return {
        "test": "TEST-BRG-010",
        "env_level": "E4",
        "case": "010",
        "claims_pass": False,
        "report_complete": reply_complete,
        "frozen_at": v10.get("recorded_at"),
        "freeze_dec": v10.get("dec"),
        "thresholds": {"BRG-010": thresholds},
        "samples": {
            "cells_total": cells_total,
            "sentences": sentences,
            "volume_levels": volumes,
            "distances_m": distances,
            "conditions": conditions,
        },
        "measurement": {
            "aec": v10.get("aec"),
            "stimulus": stim_measurement(v10),
            "spl_conditions": [
                {"volume": v, "distance_m": d, "spl_db": spl_map.get((v, d))}
                for v, d in sorted(expected_conditions)
            ],
            "note": "statistical report only (no PASS threshold, docs/23): 60-cell matrix + "
                    "missed/total and per-volume/per-distance miss rates",
        },
        "total_cells": total_cells,
        "valid_cells": valid_cells,
        "detected": total_cells - missed,
        "missed": missed,
        "miss_rate": round(missed / total_cells, 4) if total_cells else None,
        "detection_latency_ms": summarize(latencies),
        "per_volume": per_volume,
        "per_distance": per_distance,
        "matrix": matrix,
        "cells": analyzed,
        "checks": checks,
        "manual_review": {
            "status": "pending_owner",
            "note": "负责人对全部漏检格听回采录音复核，其余按 >=10%（含最慢例）抽听并签名；脚本不代签",
            "sample": [m for m in matrix if m["cell_index"] in review_ids],
        },
        "verdict": "REPORT" if reply_complete else "INCOMPLETE",
    }
