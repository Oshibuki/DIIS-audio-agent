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

MS = 1_000_000.0


def load_freeze(path=None):
    freeze = json.loads(json.dumps(DEFAULT_FREEZE))
    if path is not None:
        data = json.loads(Path(path).read_text(encoding="utf-8"))
        for key, value in data.items():
            if key == "thresholds" and isinstance(value, dict):
                for test_id, entry in value.items():
                    freeze["thresholds"].setdefault(test_id, {}).update(entry)
            else:
                freeze[key] = value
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


def load_jsonl(path):
    rows = []
    with open(path, "r", encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if not line:
                continue
            try:
                rows.append(json.loads(line))
            except json.JSONDecodeError:
                continue
    return rows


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
    return int(value) if isinstance(value, (int, float)) else default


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
