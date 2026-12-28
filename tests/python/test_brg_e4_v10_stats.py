"""P6-V10 (#79) E3 unit tests for TEST-BRG-001/002/009/010 analysis and freeze.

Synthetic artifacts only (never E4 numbers): the analyzer recomputes
observations, acoustic stimulus onsets, ledger identities, durations and
threshold verdicts exactly as it will on target-machine evidence.
"""
import json
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "scripts" / "acceptance"))

import brg_e4_lib as lib  # noqa: E402

MS = 1_000_000
FREEZE_PATH = REPO_ROOT / "evidence" / "p6" / "brg-e4-freeze.json"
FREEZE = lib.load_freeze(FREEZE_PATH)
V10 = FREEZE["v10"]


def write_json(path: Path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value), encoding="utf-8")


def write_jsonl(path: Path, rows):
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", encoding="utf-8") as handle:
        for row in rows:
            handle.write(json.dumps(row) + "\n")


def write_wav(path: Path, size=128):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b"RIFF" + b"\x00" * (size - 4))


def rel_files(prefix: str):
    return {
        "stats": f"{prefix}/stats.json",
        "ledger": f"{prefix}/ledger.jsonl",
        "loopback": f"{prefix}/loopback.jsonl",
        "loopback_wav": f"{prefix}/loopback.wav",
        "observations": f"{prefix}/observations.jsonl",
        "log": f"{prefix}/harness.log",
    }


def make_ledger(written=2, gap=False):
    rows = [
        {"gen": 1, "seq": 1, "start": 0, "end": 960, "ts_ns": 1, "wts_ns": 2, "bytes": 1920},
        {"gen": 1, "seq": 2, "start": 960, "end": 1920, "ts_ns": 3, "wts_ns": 4, "bytes": 1920},
    ]
    if gap:
        rows[1]["start"] = 1060
    rows.append({"kind": "cutoff_summary", "submitted_frames": written,
                 "written_frames": written, "discarded_stale_frames": 0,
                 "discarded_unwritten": 0, "drain_zero_frames": 1,
                 "drain_complete_ns": 10, "ledger_identity_ok": True})
    return rows[:written] + [rows[-1]]


def make_stats(start_ns, accepted_ns, *, stop_source, auto_stops=0, exit_reason="silence_confirmed",
               written=2, ledger_ok=True, source="pcm", ready_rms=-30.0):
    return {
        "aec": "apm",
        "mode": "continuous",
        "source": source,
        "ready_metric": "broadband_rms",
        "silence_metric": "broadband_rms",
        "ready": True,
        "rms_baseline_dbfs": -40.0,
        "ready_rms_dbfs": ready_rms,
        "rms_ready_delta_db": 3.0,
        "rms_baseline_frames": 10,
        "rms_ready_frames": 3,
        "rms_silence_delta_db": 2.0,
        "exit": exit_reason,
        "stop_accepted": True,
        "stop_source": stop_source,
        "playback_started_ns": start_ns,
        "accepted_ns": accepted_ns,
        "submitted_frames": written,
        "written_frames": written,
        "discarded_stale_frames": 0,
        "discarded_unwritten": 0,
        "drain_zero_frames": 1,
        "ledger_overflow": 0,
        "ledger_identity_ok": ledger_ok,
        "engine": {
            "auto_stops": auto_stops,
            "aec_health": "CONVERGED",
            "state": "SILENT",
            "decision_reason": "NOT_PLAYING",
            "decision_interrupt": False,
        },
        "control": {"last_interrupt": auto_stops > 0, "stop_receipt": True},
    }


def continuous_obs(start_ns, accepted_ns, *, step_ms=200, armed_delay_ms=200,
                   interrupt_offset_s=None, converged=True, gap_ms=None):
    rows = []
    step = step_ms * MS
    first = start_ns - 400 * MS
    last = accepted_ns + 200 * MS
    interrupt_ns = None
    if interrupt_offset_s is not None:
        interrupt_ns = start_ns + int(round(interrupt_offset_s * 1e9))
    t = first
    seq = 1
    skip_started = False
    while t <= last:
        if gap_ms and t == start_ns + 2000 * MS:
            skip_started = True
        if skip_started and gap_ms and t < start_ns + (2000 + gap_ms) * MS:
            t += step
            continue
        armed_t = start_ns + armed_delay_ms * MS
        before_start = t < start_ns
        if interrupt_ns is not None and t >= interrupt_ns:
            state_before = "ARMED" if t == interrupt_ns else "SILENT"
            state_after = "STOPPING" if t == interrupt_ns else "SILENT"
            is_int = t == interrupt_ns
            reason = "OK" if is_int else "NOT_PLAYING"
            near_end = "NEAR_END" if is_int else "ECHO_ONLY"
            duration = 160 if is_int else 0
        elif not converged or t < armed_t:
            state_before = "DISARMED"
            state_after = "DISARMED"
            is_int = False
            reason = "AEC_NOT_CONVERGED" if not before_start else "AEC_NOT_CONVERGED"
            near_end = "UNKNOWN" if not converged else "SILENCE"
            duration = 0
        else:
            state_before = "ARMED"
            state_after = "ARMED"
            is_int = False
            reason = "NO_NEAR_END"
            near_end = "ECHO_ONLY"
            duration = 0
        health = "CONVERGED" if converged and t >= armed_t else "ADAPTING"
        rows.append({
            "t_ns": t, "seq": seq, "disc": False, "health": health,
            "near_end": near_end, "reference_gap": False, "reverse_generation": 1,
            "near_end_duration_ms": duration, "reason": reason, "interrupt": is_int,
            "state_before": state_before, "state_after": state_after,
            "auto_stop_triggered": is_int, "energy_rms_dbfs": -60.0, "energy_active": False,
        })
        seq += 1
        t += step
    return rows


def make_001_segment(root: Path, round_no: int, seg_no: int, start_ns: int, active_s: float, *,
                     interrupt=False, armed_delay_ms=200, converged=True, gap_ms=None,
                     ledger_gap=False, exit_reason="silence_confirmed"):
    prefix = f"rounds/round-{round_no}/seg-{seg_no}"
    d = root / prefix
    d.mkdir(parents=True, exist_ok=True)
    accepted_ns = start_ns + int(round(active_s * 1e9))
    stop_source = "automatic_barge_in" if interrupt else "non_voice_confirmation"
    obs = continuous_obs(start_ns, accepted_ns, armed_delay_ms=armed_delay_ms,
                         interrupt_offset_s=(active_s * 0.5) if interrupt else None,
                         converged=converged, gap_ms=gap_ms)
    write_jsonl(d / "observations.jsonl", obs)
    write_json(d / "stats.json", make_stats(start_ns, accepted_ns, stop_source=stop_source,
                                             auto_stops=1 if interrupt else 0,
                                             exit_reason=exit_reason))
    write_jsonl(d / "ledger.jsonl", make_ledger(gap=ledger_gap))
    write_jsonl(d / "loopback.jsonl", [
        {"seq": 1, "t_ns": start_ns, "gen": 1, "disc": False, "rms_dbfs": -50.0,
         "tone_dbfs": -47.0, "probes": {}},
    ])
    write_wav(d / "loopback.wav")
    return {
        "id": f"r{round_no}-s{seg_no}",
        "files": rel_files(prefix),
        "ready_event": {"event": "ready", "t_ns": start_ns + armed_delay_ms * MS},
        "playback_started_ns": str(start_ns),
        "accepted_ns": str(accepted_ns),
        "stop_source": stop_source,
        "auto_interrupt": interrupt,
        "harness_exit": 0,
        "ok": True,
    }


def tts_artifact():
    tts = V10["tts_playback"]
    return {
        "kind": "tts_ltvox_pcm_s16le_48k_mono",
        "source": "tts",
        "engine": "ltvox",
        "provider": "diis-tts-ltvox-service via src/tts TtsServiceProvider",
        "format": {"sample_rate": 48000, "channels": 1, "format": "s16le"},
        "voice_id": tts["voice_id"],
        "style": tts["style"],
        "sentence_gap_ms": tts["sentence_gap_ms"],
        "text_ids": [item["id"] for item in tts["text_manifest"]],
        "manifest_sha256": tts["manifest_sha256"],
        "sha256": "c" * 64,
        "bytes": 192000,
        "duration_ms": 2000,
        "path_basename": "playback-0123456789abcdef-ltvox-01-s1.pcm",
        "service_bin_basename": "diis-tts-ltvox-service",
        "cache_hit": False,
    }


def make_001_driver(root: Path, rounds_plan):
    """rounds_plan: list of list of (active_s, interrupt) segment tuples."""
    rounds = []
    base = 10_000 * MS
    for rno, segments in enumerate(rounds_plan, 1):
        segs = []
        for sno, (active_s, interrupt) in enumerate(segments, 1):
            start = base + (rno * 1000 + sno * 700) * MS
            segs.append(make_001_segment(root, rno, sno, start, active_s, interrupt=interrupt))
        rounds.append({
            "round": rno, "target_seconds": 600, "segments": segs,
            "driver_interruptions": sum(1 for _, i in segments if i),
        })
    return {"test": "TEST-BRG-001", "case": "001", "env_level": "E4", "rounds": rounds,
            "playback_material_artifact": tts_artifact(), "driver_rc": 0}


def make_speech_trial(root: Path, prefix: str, onset_ns: int, *, item_id="barge-true-01",
                      take="take01", duration_ms=800, detected=True, latency_ms=80.0,
                      stimulus_observed=True, armed_before=True, auto_stop=True,
                      ledger_gap=False, extra=None, clip_duration_ms=None):
    d = root / prefix
    d.mkdir(parents=True, exist_ok=True)
    trial_start = onset_ns - 1200 * MS
    clip_end = onset_ns + duration_ms * MS
    acoustic_onset = onset_ns + 100 * MS
    if detected:
        candidate_t = acoustic_onset + int(round(latency_ms * MS))
        candidate_t = (candidate_t // (10 * MS)) * (10 * MS)
        stop_t = candidate_t + 150 * MS if auto_stop else clip_end + 500 * MS
    else:
        candidate_t = None
        stop_t = clip_end + 500 * MS
    auto = detected and auto_stop
    stop_source = "automatic_barge_in" if auto else "non_voice_confirmation"
    armed_t = trial_start + 300 * MS if armed_before else onset_ns + 2000 * MS

    obs = []
    t = trial_start
    seq = 1
    while t <= stop_t + 200 * MS:
        if t < armed_t:
            health, near_end, reason, duration = "ADAPTING", "UNKNOWN", "AEC_NOT_CONVERGED", 0
            state_before, state_after = "DISARMED", "DISARMED"
            is_int = False
        elif candidate_t is not None and t == candidate_t:
            health, near_end, reason, duration = "CONVERGED", "NEAR_END", "TOO_SHORT", 10
            state_before, state_after = "ARMED", "CANDIDATE"
            is_int = False
        elif candidate_t is not None and candidate_t < t < stop_t:
            health, near_end = "CONVERGED", "NEAR_END"
            duration = int((t - candidate_t) / MS) + 10
            reason = "TOO_SHORT"
            state_before, state_after = "CANDIDATE", "CANDIDATE"
            is_int = False
        elif t == stop_t and auto:
            health, near_end, reason, duration = "CONVERGED", "NEAR_END", "OK", 160
            state_before, state_after = "CANDIDATE", "STOPPING"
            is_int = True
        elif t >= stop_t:
            health, near_end, reason, duration = "CONVERGED", "ECHO_ONLY", "NOT_PLAYING", 0
            state_before = "SILENT"
            state_after = "SILENT"
            is_int = False
        else:
            health, near_end, reason, duration = "CONVERGED", "ECHO_ONLY", "NO_NEAR_END", 0
            state_before, state_after = "ARMED", "ARMED"
            is_int = False
        obs.append({
            "t_ns": t, "seq": seq, "disc": False, "health": health, "near_end": near_end,
            "reference_gap": False, "reverse_generation": 1,
            "near_end_duration_ms": duration, "reason": reason, "interrupt": is_int,
            "state_before": state_before, "state_after": state_after,
            "auto_stop_triggered": is_int, "energy_rms_dbfs": -60.0, "energy_active": False,
        })
        seq += 1
        t += 10 * MS
    write_jsonl(d / "observations.jsonl", obs)

    loopback = []
    t = trial_start
    seq = 1
    while t <= stop_t + 200 * MS:
        rms = -50.0
        if stimulus_observed and acoustic_onset <= t <= acoustic_onset + duration_ms * MS:
            rms = -35.0
        loopback.append({
            "seq": seq, "t_ns": t, "gen": 1, "disc": False,
            "rms_dbfs": rms, "tone_dbfs": -47.0, "probes": {},
        })
        seq += 1
        t += 10 * MS
    write_jsonl(d / "loopback.jsonl", loopback)
    write_wav(d / "loopback.wav")
    write_json(d / "stats.json", make_stats(
        trial_start, stop_t, stop_source=stop_source, auto_stops=1 if auto else 0,
        exit_reason="silence_confirmed", written=2, ledger_ok=not ledger_gap))
    write_jsonl(d / "ledger.jsonl", make_ledger(gap=ledger_gap))

    dm = clip_duration_ms or duration_ms
    trial = {
        "id": prefix.rsplit("/", 1)[-1],
        "item_id": item_id,
        "take": take,
        "subset": "barge-true",
        "clip": {
            "file": f"{item_id}-{take}.wav", "sha256": "a" * 64,
            "duration_ms": dm, "sample_rate": 48000, "channels": 2,
            "bytes": 1000, "synthetic": False,
        },
        "files": rel_files(prefix),
        "onset_annotation_ns": str(onset_ns),
        "clip_end_annotation_ns": str(clip_end),
        "pw_play_exit": {"code": 0, "signal": None},
        "harness_exit": 0,
        "harness_signal": None,
        "ok": True,
        "error": None,
    }
    if extra:
        trial.update(extra)
    return trial


def make_002_driver(root: Path, *, detect_overrides=None, latency_overrides=None,
                    drop_last=False, stimulus_override=None, armed_override=None):
    schedule = V10["samples"]["BRG-002"]["schedule"]
    trials = []
    base = 100_000 * MS
    length = len(schedule) - (1 if drop_last else 0)
    for idx in range(length):
        slot = schedule[idx]
        onset = base + idx * 10_000 * MS
        detected = True
        if detect_overrides and idx in detect_overrides:
            detected = detect_overrides[idx]
        latency = 80.0
        if latency_overrides and idx in latency_overrides:
            latency = latency_overrides[idx]
        stimulus_observed = True
        if stimulus_override is not None and idx == stimulus_override:
            stimulus_observed = False
        armed_before = True
        if armed_override is not None and idx == armed_override:
            armed_before = False
        t = make_speech_trial(
            root, f"trials/002-{idx + 1:02d}", onset,
            item_id=slot["id"], take=slot["take"], detected=detected,
            latency_ms=latency, stimulus_observed=stimulus_observed,
            armed_before=armed_before,
            extra={"schedule_index": idx + 1},
        )
        trials.append(t)
    return {
        "test": "TEST-BRG-002", "case": "002", "env_level": "E4",
        "trials": trials, "playback_material_artifact": tts_artifact(),
        "driver_rc": 0, "takes_manifest_kind": "recorded",
    }


def make_009_segment(root: Path, seg_no: int, start_ns: int, active_s: float, *,
                     interrupt=False, interrupt_offset_s=None):
    seg = make_001_segment(root, 9, seg_no, start_ns, active_s, interrupt=interrupt,
                           armed_delay_ms=200)
    if interrupt and interrupt_offset_s is not None:
        # Rebuild observations with the interrupt at the requested offset.
        prefix = f"rounds/round-9/seg-{seg_no}"
        accepted_ns = start_ns + int(round(active_s * 1e9))
        write_jsonl(root / prefix / "observations.jsonl", continuous_obs(
            start_ns, accepted_ns, armed_delay_ms=200, interrupt_offset_s=interrupt_offset_s))
    return seg


def make_009_clips(seg1_start, seg2_start, *, bad_subset=False):
    clips = []
    items = [f"barge-nonvoice-{i:02d}" for i in range(1, 11)] + \
            [f"barge-bg-{i:02d}" for i in range(1, 11)]
    for loop_round, seg_start, seg_id in ((1, seg1_start, "s1"), (2, seg2_start, "s2")):
        for i, item in enumerate(items, 1):
            subset = item.rsplit("-", 1)[0]
            if bad_subset and loop_round == 1 and i == 1:
                subset = "barge-true"
            play = seg_start + (10 * (i - 1) + loop_round * 100) * MS
            clips.append({
                "loop_round": loop_round, "index_in_round": i, "item_id": item,
                "take": "take01", "subset": subset, "segment_id": seg_id,
                "clip": {"file": f"{item}-take01.wav", "sha256": "b" * 64,
                         "duration_ms": 300, "synthetic": False, "bytes": 1000},
                "play_annotation_ns": str(play),
                "clip_end_annotation_ns": str(play + 300 * MS),
                "pw_play_exit": {"code": 0, "signal": None},
            })
    return clips


def make_009_driver(root: Path, *, active1=1700.0, active2=5500.0, bad_subset=False):
    raw = 200_000 * MS
    seg1 = make_009_segment(root, 1, raw, active1, interrupt=True, interrupt_offset_s=active1)
    seg2 = make_009_segment(root, 2, raw + int(active1 * 1e9) + 1000 * MS, active2)
    return {
        "test": "TEST-BRG-009", "case": "009", "env_level": "E4",
        "target_seconds": 7200,
        "segments": [seg1, seg2],
        "clips": make_009_clips(raw, raw + int(active1 * 1e9) + 1000 * MS, bad_subset=bad_subset),
        "playback_material_artifact": tts_artifact(),
        "interference_loops_completed": 2,
        "driver_rc": 0,
    }


def make_010_driver(root: Path, *, missed_cells=None, bad_spl=False, drop_last=False):
    samples = V10["samples"]["BRG-010"]
    cells = []
    idx = 0
    base = 300_000 * MS
    for sentence in samples["sentences"]:
        for cond in samples["conditions"]:
            idx += 1
            if drop_last and idx == 60:
                continue
            detected = True
            if missed_cells and idx in missed_cells:
                detected = False
            onset = base + idx * 10_000 * MS
            t = make_speech_trial(
                root, f"cells/010-{idx:02d}", onset,
                item_id=sentence, take=cond["take"], detected=detected,
                extra={
                    "cell_index": idx,
                    "sentence_id": sentence,
                    "volume": cond["volume"],
                    "distance_m": cond["distance_m"],
                },
            )
            cells.append(t)
    spl_conditions = []
    for cond in samples["conditions"]:
        spl_conditions.append({
            "volume": cond["volume"],
            "distance_m": cond["distance_m"],
            "spl_db": 45.0 + 10.0 * ("low", "medium", "high").index(cond["volume"]),
        })
    spl = {"conditions": spl_conditions}
    if bad_spl:
        spl = {"conditions": spl_conditions[:-1]}
    return {
        "test": "TEST-BRG-010", "case": "010", "env_level": "E4",
        "cells": cells, "spl": spl, "playback_material_artifact": tts_artifact(),
        "driver_rc": 0, "takes_manifest_kind": "recorded",
    }


class FreezeV10Test(unittest.TestCase):
    def test_freeze_has_v10_blocks_frozen_before_formal_data(self):
        self.assertIn("v10", FREEZE)
        self.assertEqual(V10["dec"], "DEC-P6-008")
        self.assertTrue(V10["recorded_at"])
        self.assertTrue(V10["recorded_before_formal_data"])

    def test_thresholds_match_proposed_not_widened(self):
        t1 = V10["thresholds"]["BRG-001"]
        self.assertEqual(t1["interruptions_per_10min_max"],
                         t1["proposed_interruptions_per_10min_max"])
        self.assertEqual(t1["interruptions_per_10min_max"], 1)
        t2 = V10["thresholds"]["BRG-002"]
        self.assertEqual(t2["miss_rate_max"], t2["proposed_miss_rate_max"])
        self.assertEqual(t2["p95_ms_max"], t2["proposed_p95_ms_max"])
        self.assertEqual(t2["miss_rate_max"], 0.10)
        self.assertEqual(t2["p95_ms_max"], 300.0)
        self.assertTrue(V10["thresholds"]["BRG-009"]["report_only"])
        self.assertTrue(V10["thresholds"]["BRG-010"]["report_only"])
        self.assertIsNone(V10["thresholds"]["BRG-009"]["pass_threshold"])
        self.assertIsNone(V10["thresholds"]["BRG-010"]["pass_threshold"])

    def test_tts_playback_material_frozen_before_formal_data(self):
        tts = V10["tts_playback"]
        self.assertEqual(tts["dec"], "DEC-P6-010")
        self.assertTrue(tts["recorded_at"])
        self.assertTrue(tts["recorded_before_formal_data"])
        self.assertEqual(tts["source"], "tts")
        self.assertEqual(tts["engine"], "ltvox")
        self.assertEqual(tts["format"], {"sample_rate": 48000, "channels": 1, "format": "s16le"})
        self.assertTrue(tts["loop"])
        self.assertEqual(tts["ready_metric"], "broadband_rms")
        self.assertEqual(tts["silence_metric"], "broadband_rms")
        self.assertEqual(tts["ready_delta_db"], 3.0)
        self.assertEqual(tts["silence_delta_db"], 2.0)
        self.assertGreaterEqual(len(tts["text_manifest"]), 1)
        self.assertTrue(lib._valid_sha256(tts["manifest_sha256"]))
        self.assertEqual(lib.tts_manifest_sha256(tts), tts["manifest_sha256"])
        self.assertEqual(lib.DEFAULT_V10["tts_playback"]["manifest_sha256"],
                         tts["manifest_sha256"])
        self.assertEqual(V10["energy_enter_dbfs"], -40.0)
        self.assertEqual(V10["energy_exit_dbfs"], -50.0)
        self.assertEqual(V10["gap_max_missing_frames"], 20)

    def test_sample_sizes_match_q7(self):
        s = V10["samples"]
        self.assertEqual((s["BRG-001"]["rounds"], s["BRG-001"]["round_seconds"]), (3, 600))
        self.assertEqual(s["BRG-002"]["interruptions"], 50)
        self.assertEqual(len(s["BRG-002"]["schedule"]), 50)
        pairs = {(x["id"], x["take"]) for x in s["BRG-002"]["schedule"]}
        self.assertEqual(len(pairs), 50)
        self.assertTrue(all(x["id"].startswith("barge-true-") for x in s["BRG-002"]["schedule"]))
        self.assertGreaterEqual(s["BRG-009"]["min_playback_seconds"], 7200)
        self.assertEqual(s["BRG-009"]["bin_seconds"], 1800)
        self.assertEqual(s["BRG-009"]["interference_items"], 20)
        s10 = s["BRG-010"]
        self.assertEqual(len(s10["sentences"]), 10)
        self.assertEqual(len(s10["volume_levels"]), 3)
        self.assertEqual(len(s10["distances_m"]), 2)
        self.assertEqual(len(s10["conditions"]), 6)
        self.assertEqual(s10["cells_total"], 60)
        takes = {(c["volume"], float(c["distance_m"])): c["take"] for c in s10["conditions"]}
        self.assertEqual(len(set(takes.values())), 6)


class Evaluate001Tests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def test_three_clean_rounds_pass(self):
        driver = make_001_driver(self.root, [
            [(600.0, False)], [(600.0, False)], [(600.0, False)],
        ])
        summary = lib.evaluate_001(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "PASS")
        self.assertTrue(summary["claims_pass"])
        self.assertEqual(len(summary["rounds"]), 3)
        for r in summary["rounds"]:
            self.assertEqual(r["interruptions"], 0)
            self.assertGreaterEqual(r["active_seconds"], 600.0)
            self.assertTrue(r["ok"])

    def test_one_interrupt_with_restart_segment_passes(self):
        driver = make_001_driver(self.root, [
            [(300.0, True), (300.0, False)], [(600.0, False)], [(600.0, False)],
        ])
        summary = lib.evaluate_001(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "PASS")
        r1 = summary["rounds"][0]
        self.assertEqual(r1["interruptions"], 1)
        self.assertGreaterEqual(r1["active_seconds"], 600.0)
        self.assertTrue(r1["ok"])

    def test_two_interrupts_in_round_fail(self):
        driver = make_001_driver(self.root, [
            [(300.0, True), (300.0, True), (300.0, False)],
            [(600.0, False)], [(600.0, False)],
        ])
        summary = lib.evaluate_001(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")
        self.assertEqual(summary["rounds"][0]["interruptions"], 2)
        self.assertFalse(summary["rounds"][0]["ok"])

    def test_short_round_fails(self):
        driver = make_001_driver(self.root, [
            [(599.0, False)], [(600.0, False)], [(600.0, False)],
        ])
        summary = lib.evaluate_001(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")
        self.assertFalse(summary["rounds"][0]["ok"])

    def test_missing_convergence_within_10s_fails(self):
        driver = make_001_driver(self.root, [
            [(600.0, False)], [(600.0, False)], [(600.0, False)],
        ])
        # Rebuild round 1 segment with armed delay > 10 s.
        seg = make_001_segment(self.root, 1, 1, 10_000 * MS + 700 * MS, 600.0,
                               armed_delay_ms=12_000)
        driver["rounds"][0]["segments"] = [seg]
        summary = lib.evaluate_001(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")
        self.assertFalse(summary["rounds"][0]["ok"])

    def test_observation_gap_fails(self):
        driver = make_001_driver(self.root, [
            [(600.0, False)], [(600.0, False)], [(600.0, False)],
        ])
        seg = make_001_segment(self.root, 1, 1, 10_000 * MS + 700 * MS, 600.0, gap_ms=1000)
        driver["rounds"][0]["segments"] = [seg]
        summary = lib.evaluate_001(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")
        self.assertFalse(summary["rounds"][0]["ok"])

    def test_ledger_identity_violation_fails(self):
        driver = make_001_driver(self.root, [
            [(600.0, False)], [(600.0, False)], [(600.0, False)],
        ])
        seg = make_001_segment(self.root, 1, 1, 10_000 * MS + 700 * MS, 600.0,
                               ledger_gap=True)
        driver["rounds"][0]["segments"] = [seg]
        summary = lib.evaluate_001(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")

    def test_tone_source_or_missing_tts_material_fails(self):
        driver = make_001_driver(self.root, [
            [(600.0, False)], [(600.0, False)], [(600.0, False)],
        ])
        seg = make_001_segment(self.root, 1, 1, 10_000 * MS + 700 * MS, 600.0)
        stats_path = self.root / seg["files"]["stats"]
        stats = json.loads(stats_path.read_text(encoding="utf-8"))
        stats["source"] = "tone"
        stats_path.write_text(json.dumps(stats), encoding="utf-8")
        driver["rounds"][0]["segments"] = [seg]
        summary = lib.evaluate_001(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")
        failed = {c["name"] for c in summary["rounds"][0]["segments"][0]["checks"]
                  if not c["ok"]}
        self.assertIn("playback-source-tts-pcm", failed)

        driver = make_001_driver(self.root, [
            [(600.0, False)], [(600.0, False)], [(600.0, False)],
        ])
        del driver["playback_material_artifact"]
        summary = lib.evaluate_001(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")
        failed = {c["name"] for c in summary["checks"] if not c["ok"]}
        self.assertIn("tts-playback-artifact", failed)

    def test_ready_rms_below_baseline_delta_fails(self):
        driver = make_001_driver(self.root, [
            [(600.0, False)], [(600.0, False)], [(600.0, False)],
        ])
        seg = make_001_segment(self.root, 1, 1, 10_000 * MS + 700 * MS, 600.0)
        stats_path = self.root / seg["files"]["stats"]
        stats = json.loads(stats_path.read_text(encoding="utf-8"))
        stats["ready_rms_dbfs"] = -38.0  # baseline -40 + 3 dB not reached
        stats_path.write_text(json.dumps(stats), encoding="utf-8")
        driver["rounds"][0]["segments"] = [seg]
        summary = lib.evaluate_001(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")
        failed = {c["name"] for c in summary["rounds"][0]["segments"][0]["checks"]
                  if not c["ok"]}
        self.assertIn("ready-rms-criterion", failed)


class Evaluate002Tests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def test_50_detections_pass_with_latency_and_schedule(self):
        driver = make_002_driver(self.root)
        summary = lib.evaluate_002(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "PASS")
        self.assertTrue(summary["claims_pass"])
        self.assertEqual(summary["n_trials"], 50)
        self.assertEqual(summary["missed"], 0)
        self.assertEqual(summary["miss_rate"], 0.0)
        self.assertAlmostEqual(summary["detection_latency_ms"]["p95"], 80.0, places=1)

    def test_five_misses_at_10_percent_still_pass(self):
        driver = make_002_driver(self.root, detect_overrides={i: False for i in range(5)})
        summary = lib.evaluate_002(driver, FREEZE, self.root)
        self.assertEqual(summary["missed"], 5)
        self.assertEqual(summary["miss_rate"], 0.1)
        self.assertEqual(summary["verdict"], "PASS")

    def test_six_misses_fail(self):
        driver = make_002_driver(self.root, detect_overrides={i: False for i in range(6)})
        summary = lib.evaluate_002(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")
        self.assertEqual(summary["missed"], 6)

    def test_latency_p95_over_300ms_fails(self):
        overrides = {46: 305.0, 47: 310.0, 48: 315.0, 49: 320.0}
        driver = make_002_driver(self.root, latency_overrides=overrides)
        summary = lib.evaluate_002(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")
        self.assertGreater(summary["detection_latency_ms"]["p95"], 300.0)

    def test_missing_trial_or_schedule_mismatch_fails(self):
        driver = make_002_driver(self.root, drop_last=True)
        summary = lib.evaluate_002(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")
        driver = make_002_driver(self.root)
        driver["trials"][0]["take"] = "wrong-take"
        summary = lib.evaluate_002(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")

    def test_unobserved_stimulus_is_invalid_not_a_miss(self):
        driver = make_002_driver(self.root, stimulus_override=3)
        summary = lib.evaluate_002(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")
        self.assertFalse(summary["trials"][3]["ok"])

    def test_not_armed_before_stimulus_fails(self):
        driver = make_002_driver(self.root, armed_override=2)
        summary = lib.evaluate_002(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")
        self.assertFalse(summary["trials"][2]["ok"])

    def test_speech_trials_require_tts_pcm_playback_source(self):
        driver = make_002_driver(self.root)
        trial = driver["trials"][0]
        stats_path = self.root / trial["files"]["stats"]
        stats = json.loads(stats_path.read_text(encoding="utf-8"))
        stats["source"] = "tone"
        stats_path.write_text(json.dumps(stats), encoding="utf-8")
        summary = lib.evaluate_002(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "FAIL")
        self.assertIn("playback-source-tts-pcm", summary["trials"][0]["failed_checks"])


class Evaluate009Tests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def test_two_hour_report_bins_and_sample_size(self):
        driver = make_009_driver(self.root)
        summary = lib.evaluate_009(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "REPORT")
        self.assertTrue(summary["report_complete"])
        self.assertFalse(summary["claims_pass"])
        self.assertAlmostEqual(summary["total_playback_seconds"], 7200.0, places=0)
        self.assertAlmostEqual(summary["playback_hours"], 2.0, places=2)
        self.assertEqual(summary["total_interrupts"], 1)
        self.assertAlmostEqual(summary["interrupts_per_hour"], 0.5, places=2)
        self.assertEqual(len(summary["bins"]), 4)
        self.assertEqual(summary["bins"][0]["interrupts"], 1)
        self.assertEqual(summary["bins"][0]["playback_segments"], 2)
        self.assertEqual(summary["loop_rounds"], 2)
        self.assertEqual(summary["clips_played"], 40)

    def test_short_run_or_true_clip_fails_report_completeness(self):
        driver = make_009_driver(self.root, active1=1600.0, active2=5500.0)
        summary = lib.evaluate_009(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "INCOMPLETE")
        self.assertFalse(summary["report_complete"])
        driver = make_009_driver(self.root, bad_subset=True)
        summary = lib.evaluate_009(driver, FREEZE, self.root)
        self.assertFalse(summary["report_complete"])


class Evaluate010Tests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def test_60_cell_matrix_report(self):
        driver = make_010_driver(self.root)
        summary = lib.evaluate_010(driver, FREEZE, self.root)
        self.assertEqual(summary["verdict"], "REPORT")
        self.assertTrue(summary["report_complete"])
        self.assertFalse(summary["claims_pass"])
        self.assertEqual(summary["total_cells"], 60)
        self.assertEqual(summary["missed"], 0)
        self.assertEqual(len(summary["matrix"]), 60)
        cell = summary["matrix"][0]
        for key in ("sentence_id", "volume", "distance_m", "take", "detected",
                    "detection_latency_ms", "stimulus_observed", "spl_db"):
            self.assertIn(key, cell)
        self.assertIn("per_volume", summary)
        self.assertIn("per_distance", summary)

    def test_missing_spl_or_cell_incomplete(self):
        driver = make_010_driver(self.root, bad_spl=True)
        summary = lib.evaluate_010(driver, FREEZE, self.root)
        self.assertFalse(summary["report_complete"])
        driver = make_010_driver(self.root, drop_last=True)
        summary = lib.evaluate_010(driver, FREEZE, self.root)
        self.assertFalse(summary["report_complete"])


if __name__ == "__main__":
    unittest.main()
