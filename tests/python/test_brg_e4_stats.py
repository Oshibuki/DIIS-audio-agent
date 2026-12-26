"""P6-V8 (#77) E3 unit tests for the barge-in E4 analysis/verdict logic.

Builds synthetic raw artifacts (in temp dirs) shaped like the harness/driver
output and checks the PASS/FAIL rules: 007 stop accepted p95<=50 ms, 008
external-loopback silence p95<=250 ms, >=30 trials across three waterlines,
StopReceipt completeness/frontier match, ledger identity, independent silence
recomputation, and TEST-BRG-003 auto-interrupt=0 / explicit stop checks.
No device is used; these are E3 model tests, never E4 numbers.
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
FREEZE = lib.load_freeze()


def write_json(path: Path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value), encoding="utf-8")


def write_jsonl(path: Path, rows):
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", encoding="utf-8") as handle:
        for row in rows:
            handle.write(json.dumps(row) + "\n")


def make_stop_artifact(root: Path, trial_id: str, *, accepted_offset_ms=2.0,
                       silence_ms=50.0, break_identity=False, break_receipt=False,
                       break_recompute=False, frontier_mismatch=False,
                       ledger_gap=False):
    prefix = f"trials/{trial_id}"
    d = root / prefix
    d.mkdir(parents=True, exist_ok=True)
    accepted = 1_000_000_000
    sent = accepted - int(accepted_offset_ms * MS)
    written = 10
    submitted = 15
    stale = 0
    unwritten = submitted - written - stale
    if break_identity:
        unwritten += 1
    frontier = written * 480
    receipt_frontier = frontier + (480 if frontier_mismatch else 0)
    ledger_rows = []
    for i in range(written):
        ledger_rows.append({
            "gen": 1, "seq": i, "start": i * 480, "end": (i + 1) * 480,
            "ts_ns": accepted - 100 * MS + i * 10 * MS,
            "wts_ns": accepted - 90 * MS + i * 10 * MS, "bytes": 1920,
        })
    if ledger_gap:
        ledger_rows[5]["start"] += 480
    ledger_rows.append({
        "kind": "cutoff_summary", "submitted_frames": submitted,
        "written_frames": written, "discarded_stale_frames": stale,
        "discarded_unwritten": unwritten, "drain_zero_frames": 6,
        "drain_complete_ns": accepted + 20 * MS, "ledger_identity_ok": not break_identity,
    })
    write_jsonl(d / "ledger.jsonl", ledger_rows)
    frames = []
    seq = 0
    for i in range(6):
        frames.append({"seq": seq, "t_ns": accepted - 100 * MS + i * 10 * MS, "gen": 1,
                       "disc": False, "rms_dbfs": -41.0, "tone_dbfs": -36.0, "probes": {}})
        seq += 1
    quiet_count = 6 if not break_recompute else 4
    for i in range(1, quiet_count + 1):
        frames.append({"seq": seq, "t_ns": accepted + i * 10 * MS, "gen": 1,
                       "disc": False, "rms_dbfs": -41.0, "tone_dbfs": -70.0, "probes": {}})
        seq += 1
    write_jsonl(d / "loopback.jsonl", frames)
    (d / "loopback.wav").write_bytes(b"RIFF" + b"\0" * 100)
    confirmed = accepted + int(silence_ms * MS)
    if break_recompute:
        confirmed = accepted + 50 * MS  # loopback only shows 40 ms quiet
    stats = {
        "exit": "silence_confirmed",
        "stop_accepted": True,
        "stop_source": "non_voice_confirmation",
        "cutoff_enabled": True,
        "pre_stop_tone_max_dbfs": -36.0,
        "accepted_ns": accepted,
        "submitted_samples_at_stop": frontier,
        "silence_confirmed_ns": confirmed,
        "silence_onset_ns": accepted + 10 * MS,
        "physical_silence_recorded": True,
        "submitted_frames": submitted,
        "written_frames": written,
        "discarded_stale_frames": stale,
        "discarded_unwritten": unwritten,
        "drain_zero_frames": 6,
        "drain_complete_ns": accepted + 20 * MS,
        "drain_complete": True,
        "ledger_identity_ok": not break_identity,
        "ledger_overflow": 0,
        "control": {
            "playback_tx_id": f"tx-{trial_id}",
            "physical_silence": {
                "method": "external_loopback",
                "observed_ns": str(confirmed),
                "ledger_identity_ok": not break_identity,
            },
        },
    }
    write_json(d / "stats.json", stats)
    receipt = {"playback_tx_id": f"tx-{trial_id}", "accepted_ns": str(accepted),
               "submitted_frontier": receipt_frontier}
    if break_receipt:
        receipt.pop("submitted_frontier")
    write_json(d / "receipt.json", {"receipt": receipt, "sent_ns": str(sent)})
    return {
        "id": trial_id, "level": "low", "prime_frames": 40,
        "sent_ns": str(sent), "received_ns": str(accepted + MS), "receipt": receipt,
        "harness_exit": 0,
        "files": {
            "stats": f"{prefix}/stats.json", "ledger": f"{prefix}/ledger.jsonl",
            "loopback": f"{prefix}/loopback.jsonl",
            "loopback_wav": f"{prefix}/loopback.wav",
            "observations": f"{prefix}/observations.jsonl",
            "receipt": f"{prefix}/receipt.json", "log": f"{prefix}/harness.log",
        },
    }


def make_0708_driver(root: Path, per_level=10, **overrides):
    trials = []
    n = 0
    for i in range(per_level):
        for level in FREEZE["levels"]:
            n += 1
            trial_id = f"t{n:02d}-{level['name']}-{i + 1}"
            rec = make_stop_artifact(root, trial_id, **overrides)
            rec["level"] = level["name"]
            rec["prime_frames"] = level["prime_frames"]
            trials.append(rec)
    return {"test": "TEST-BRG-007/008", "case": "007-008", "trials": trials}


def make_003_session(root: Path, entry: str, *, break_stim=False, break_interrupt=False,
                     break_auto_stop=False, break_state=False):
    prefix = f"sessions/{entry}"
    d = root / prefix
    d.mkdir(parents=True, exist_ok=True)
    accepted = 30_000_000_000
    windows = []
    loopback = []
    observations = []
    seq = 0
    for i in range(20):
        onset = 1_000_000_000 + i * 1_000_000_000
        offset = onset + 250 * MS
        windows.append({"index": i + 1, "onset_ns": str(onset), "offset_ns": str(offset)})
        for j in range(4):
            ts = onset + 50 * MS + j * 10 * MS
            probe = -35.0 if (not (break_stim and i == 3) and not (break_stim and j < 3)) else -70.0
            loopback.append({"seq": seq, "t_ns": ts, "gen": 1, "disc": False,
                             "rms_dbfs": -41.0, "tone_dbfs": -36.0,
                             "probes": {"3000.00": probe}})
            interrupt = bool(break_interrupt and i == 5 and j == 0)
            observations.append({"t_ns": ts, "seq": seq, "reason": "AEC_UNAVAILABLE",
                                 "interrupt": interrupt, "health": "UNAVAILABLE"})
            seq += 1
    for i in range(1, 6):
        loopback.append({"seq": seq, "t_ns": accepted + i * 10 * MS, "gen": 1, "disc": False,
                         "rms_dbfs": -41.0, "tone_dbfs": -70.0, "probes": {"3000.00": -70.0}})
        seq += 1
    written = 100
    frontier = written * 480
    ledger = [{"gen": 1, "seq": i, "start": i * 480, "end": (i + 1) * 480,
               "ts_ns": accepted - 1000 * MS + i * 10 * MS,
               "wts_ns": accepted - 990 * MS + i * 10 * MS, "bytes": 1920}
              for i in range(written)]
    ledger.append({"kind": "cutoff_summary", "submitted_frames": 120,
                   "written_frames": written, "discarded_stale_frames": 0,
                   "discarded_unwritten": 20, "drain_zero_frames": 6,
                   "drain_complete_ns": accepted + 20 * MS, "ledger_identity_ok": True})
    write_jsonl(d / "ledger.jsonl", ledger)
    write_jsonl(d / "loopback.jsonl", loopback)
    write_jsonl(d / "observations.jsonl", observations)
    (d / "loopback.wav").write_bytes(b"RIFF" + b"\0" * 100)
    confirmed = accepted + 50 * MS
    stats = {
        "exit": "silence_confirmed", "stop_accepted": True,
        "stop_source": "non_voice_confirmation", "accepted_ns": accepted,
        "submitted_samples_at_stop": frontier,
        "silence_confirmed_ns": confirmed,
        "physical_silence_recorded": True,
        "submitted_frames": 120, "written_frames": written,
        "discarded_stale_frames": 0, "discarded_unwritten": 20,
        "drain_zero_frames": 6, "drain_complete_ns": accepted + 20 * MS,
        "drain_complete": True, "ledger_identity_ok": True, "ledger_overflow": 0,
        "engine": {
            "state": "ARMED" if break_state else "SILENT",
            "aec_health": "UNAVAILABLE",
            "auto_stops": 1 if break_auto_stop else 0,
            "explicit_stops": 1, "physical_silences": 0,
        },
        "control": {
            "playback_tx_id": f"tx-003-{entry}", "last_interrupt": False,
            "last_stop_source": "non_voice_confirmation",
            "physical_silence": {"method": "external_loopback",
                                 "observed_ns": str(confirmed),
                                 "ledger_identity_ok": True},
        },
    }
    write_json(d / "stats.json", stats)
    receipt = {"playback_tx_id": f"tx-003-{entry}", "accepted_ns": str(accepted),
               "submitted_frontier": frontier}
    return {
        "entry": entry, "source": "non_voice_confirmation", "windows": windows,
        "sent_ns": str(accepted - 2 * MS), "received_ns": str(accepted + MS),
        "status_before_stop": {
            "aec_health": "UNAVAILABLE", "gate_reason": "AEC_UNAVAILABLE",
            "last_interrupt": False,
        },
        "receipt": receipt, "harness_exit": 0,
        "files": {
            "stats": f"{prefix}/stats.json", "ledger": f"{prefix}/ledger.jsonl",
            "loopback": f"{prefix}/loopback.jsonl",
            "loopback_wav": f"{prefix}/loopback.wav",
            "observations": f"{prefix}/observations.jsonl",
            "receipt": f"{prefix}/receipt.json", "log": f"{prefix}/harness.log",
        },
    }


class BrgE4AnalysisTests(unittest.TestCase):
    def test_007_008_pass_requires_30_trials_and_thresholds(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = make_0708_driver(root, per_level=10)
            summary = lib.evaluate_007_008(driver, FREEZE, root)
            self.assertEqual(summary["verdict"], "PASS", summary["checks"])
            self.assertEqual(summary["n_trials"], 30)
            self.assertEqual(summary["per_level_counts"], {"low": 10, "mid": 10, "high": 10})
            self.assertAlmostEqual(summary["stop_accepted_latency_ms"]["p95"], 2.0)
            self.assertAlmostEqual(summary["physical_silence_latency_ms"]["p95"], 50.0)
            self.assertEqual(summary["trials"][0]["ledger_identity"]["discarded_unwritten"], 5)

    def test_too_few_trials_or_level_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            summary = lib.evaluate_007_008(make_0708_driver(root, per_level=2), FREEZE, root)
            self.assertEqual(summary["verdict"], "FAIL")
            failed = {c["name"] for c in summary["checks"] if not c["ok"]}
            self.assertIn("trial-count", failed)
            self.assertIn("level-low-count", failed)

    def test_receipt_completeness_and_frontier_are_enforced(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            summary = lib.evaluate_007_008(make_0708_driver(root, per_level=10, break_receipt=True),
                                           FREEZE, root)
            self.assertEqual(summary["verdict"], "FAIL")
            self.assertFalse(summary["trials"][0]["ok"])

        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            summary = lib.evaluate_007_008(
                make_0708_driver(root, per_level=10, frontier_mismatch=True), FREEZE, root)
            self.assertEqual(summary["verdict"], "FAIL")

    def test_ledger_identity_and_cursor_gap_fail(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            summary = lib.evaluate_007_008(
                make_0708_driver(root, per_level=10, break_identity=True), FREEZE, root)
            self.assertEqual(summary["verdict"], "FAIL")
            failed = {c["name"] for c in summary["trials"][0]["checks"] if not c["ok"]}
            self.assertIn("ledger-identity", failed)

        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            summary = lib.evaluate_007_008(
                make_0708_driver(root, per_level=10, ledger_gap=True), FREEZE, root)
            self.assertEqual(summary["verdict"], "FAIL")
            failed = {c["name"] for c in summary["trials"][0]["checks"] if not c["ok"]}
            self.assertIn("ledger-cursor-dense", failed)

    def test_silence_recomputed_independently_and_threshold_applied(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            summary = lib.evaluate_007_008(
                make_0708_driver(root, per_level=10, break_recompute=True), FREEZE, root)
            self.assertEqual(summary["verdict"], "FAIL")
            failed = {c["name"] for c in summary["trials"][0]["checks"] if not c["ok"]}
            self.assertIn("silence-confirmed-matches-harness", failed)

        # 300 ms silence exceeds the frozen 250 ms line -> FAIL on p95.
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = make_0708_driver(root, per_level=10)
            for trial in driver["trials"]:
                d = root / Path(trial["files"]["stats"]).parent
                stats = json.loads((d / "stats.json").read_text())
                accepted = stats["accepted_ns"]
                frames = lib.load_jsonl(d / "loopback.jsonl")
                frames = [f for f in frames if f["t_ns"] <= accepted]
                frames += [
                    {"seq": 100 + i, "t_ns": accepted + i * 10 * MS, "gen": 1,
                     "disc": False, "rms_dbfs": -41.0, "tone_dbfs": -36.0, "probes": {}}
                    for i in range(1, 26)
                ]
                frames += [
                    {"seq": 200 + i, "t_ns": accepted + (250 + i * 10) * MS, "gen": 1,
                     "disc": False, "rms_dbfs": -41.0, "tone_dbfs": -70.0, "probes": {}}
                    for i in range(1, 6)
                ]
                write_jsonl(d / "loopback.jsonl", frames)
                stats["silence_confirmed_ns"] = accepted + 300 * MS
                stats["control"]["physical_silence"]["observed_ns"] = str(accepted + 300 * MS)
                write_json(d / "stats.json", stats)
            summary = lib.evaluate_007_008(driver, FREEZE, root)
            self.assertEqual(summary["verdict"], "FAIL")
            failed = {c["name"] for c in summary["checks"] if not c["ok"]}
            self.assertIn("brg-008-p95-le-250ms", failed)

    def test_003_pass_and_failure_modes(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = {"test": "TEST-BRG-003", "case": "003", "sessions": [
                make_003_session(root, "web"), make_003_session(root, "cli")]}
            summary = lib.evaluate_003(driver, FREEZE, root)
            self.assertEqual(summary["verdict"], "PASS", summary["checks"])
            self.assertEqual(summary["auto_interrupts"], 0)
            self.assertEqual(summary["interruptions_per_session"], {"web": 20, "cli": 20})
            self.assertAlmostEqual(summary["sessions"][0]["explicit_stop_silence_latency_ms"], 50.0)

        for kwargs, needle in (
            ({"break_stim": True}, "stimulus-acoustically-detected-all"),
            ({"break_interrupt": True}, "gate-interrupts-zero"),
            ({"break_auto_stop": True}, "engine-auto-stops-zero"),
            ({"break_state": True}, "engine-physical-state-silent"),
        ):
            with tempfile.TemporaryDirectory() as td:
                root = Path(td)
                driver = {"sessions": [
                    make_003_session(root, "web", **kwargs),
                    make_003_session(root, "cli"),
                ]}
                summary = lib.evaluate_003(driver, FREEZE, root)
                self.assertEqual(summary["verdict"], "FAIL")
                failed = set()
                for session in summary["sessions"]:
                    failed |= {c["name"] for c in session["checks"] if not c["ok"]}
                self.assertIn(needle, failed)

        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = {"sessions": [make_003_session(root, "web")]}
            summary = lib.evaluate_003(driver, FREEZE, root)
            self.assertEqual(summary["verdict"], "FAIL")
            self.assertIn("both-entries-present",
                          {c["name"] for c in summary["checks"] if not c["ok"]})

    def test_smoke_reports_margin_without_pass_claim(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = make_0708_driver(root, per_level=1)
            summary = lib.evaluate_smoke(driver, FREEZE, root)
            self.assertTrue(summary["smoke"])
            self.assertFalse(summary["claims_pass"])
            self.assertEqual(summary["verdict"], "INFO")
            self.assertIsNotNone(summary["margin"]["worst_case_margin_db"])


if __name__ == "__main__":
    unittest.main()
