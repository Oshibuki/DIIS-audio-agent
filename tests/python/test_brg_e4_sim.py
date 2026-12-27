"""P6 software-simulation pipeline (E3, DEC-P6-013) deterministic unit tests.

Covers the separate simulation freeze (sim-only calibration parameters and
unmodified thresholds), the simulation summary adaptation (never an E4 PASS
claim), the own-stream relinker plan (only the harness streams, never foreign
nodes), and the `--simulation` zh-barge corpus verify branch (formal human
recording rules stay strict).
"""
import copy
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "scripts" / "acceptance"))
sys.path.insert(0, str(REPO_ROOT))

import brg_e4_lib as lib  # noqa: E402
import brg_e4_sim_lib as simlib  # noqa: E402
import brg_e4_trim_sim as trimlib  # noqa: E402
import zh_barge_lib as zlib  # noqa: E402
from tests.python.test_brg_e4_stats import make_003_session, make_0708_driver  # noqa: E402
from tests.python.test_brg_e4_v10_stats import (  # noqa: E402
    V10 as V10_FORMAL,
    make_001_driver,
    make_002_driver,
    make_009_driver,
    make_010_driver,
)

FORMAL_FREEZE_PATH = REPO_ROOT / "evidence" / "p6" / "brg-e4-freeze.json"
SIM_FREEZE_PATH = REPO_ROOT / "evidence" / "p6" / "brg-e4-sim-freeze.json"
VERIFY_SCRIPT = REPO_ROOT / "scripts" / "acceptance" / "zh-barge-verify.py"
BRG_E4_SCRIPT = REPO_ROOT / "scripts" / "acceptance" / "brg-e4.py"
CHECKLIST_PATH = REPO_ROOT / "evidence" / "p6" / "corpus" / "zh-barge.json"

try:
    import jsonschema
except ImportError:  # pragma: no cover
    jsonschema = None


def sim_freeze():
    return simlib.load_sim_freeze(SIM_FREEZE_PATH)


def formal_freeze():
    return lib.load_freeze(FORMAL_FREEZE_PATH)


class SimFreezeTest(unittest.TestCase):
    def test_sim_freeze_is_e3_separate_and_thresholds_unchanged(self):
        freeze = sim_freeze()
        self.assertEqual(freeze["schema"], "diis.brg-e4-sim-freeze.v1")
        self.assertEqual(freeze["dec"], "DEC-P6-013")
        self.assertEqual(freeze["evidence_level"], "E3")
        self.assertIs(freeze["formal_e4"], False)
        self.assertTrue(freeze["recorded_at"])
        self.assertIs(freeze["recorded_before_formal_data"], True)

        sim = freeze["simulation"]
        self.assertEqual(sim["playback_sink"], "diis-sim-playback")
        self.assertEqual(sim["mic_sink"], "diis-sim-mic")
        self.assertEqual(sim["capture_source"], "diis-sim-mic.monitor")
        self.assertEqual(sim["loopback_source"], "diis-sim-playback.monitor")
        self.assertEqual(sim["loopback_sink"], "diis-sim-mic")
        self.assertEqual(sim["near_end_sink"], "diis-sim-mic")
        self.assertGreater(sim["echo_path_gain"], 0.0)
        self.assertLessEqual(sim["echo_path_gain"], 1.0)
        self.assertGreaterEqual(sim["loopback_latency_msec"], 0)

        formal = formal_freeze()
        checks = simlib.validate_sim_freeze(freeze, formal)
        self.assertEqual([c for c in checks if not c[1]], [])
        # No threshold relaxation; only the simulation-only path calibration differs.
        self.assertEqual(freeze["thresholds"], formal["thresholds"])
        self.assertEqual(freeze["external_loopback_threshold_dbfs"],
                         formal["external_loopback_threshold_dbfs"])
        self.assertEqual(freeze["tone_present_dbfs"], formal["tone_present_dbfs"])
        self.assertEqual(freeze["silence_hold_ms"], formal["silence_hold_ms"])
        self.assertEqual(freeze["stimulus_present_dbfs"], formal["stimulus_present_dbfs"])
        self.assertEqual(freeze["stimulus_duration_ms"], formal["stimulus_duration_ms"])
        self.assertEqual(freeze["stimulus_gap_ms"], formal["stimulus_gap_ms"])
        self.assertEqual(freeze["interruptions_per_session"],
                         formal["interruptions_per_session"])
        self.assertEqual(freeze["trials_per_level"], formal["trials_per_level"])
        self.assertEqual(freeze["levels"], formal["levels"])
        # Linear-equivalent simulated path attenuation applied at the source level.
        self.assertAlmostEqual(
            freeze["playback_tone_level"],
            formal["playback_tone_level"] * sim["echo_path_gain"],
            places=6,
        )
        # The physical default sink/source are never the simulation target.
        for key in ("playback_sink", "mic_sink", "capture_source", "loopback_source"):
            self.assertNotIn("alsa_", sim[key])
            self.assertNotIn("pci-", sim[key])

    def test_tampered_sim_freeze_is_rejected(self):
        base = sim_freeze()
        formal = formal_freeze()
        cases = [
            ("missing-recorded-at", lambda f: f.update(recorded_at="")),
            ("recorded-before", lambda f: f.update(recorded_before_formal_data=False)),
            ("claims-e4", lambda f: f.update(evidence_level="E4")),
            ("formal-e4-true", lambda f: f.update(formal_e4=True)),
            ("threshold-007-widened",
             lambda f: f["thresholds"]["BRG-007"].update(p95_ms_max=60.0)),
            ("threshold-008-widened",
             lambda f: f["thresholds"]["BRG-008"].update(p95_ms_max=300.0)),
            ("threshold-003-nonzero",
             lambda f: f["thresholds"]["BRG-003"].update(auto_interrupts_max=1)),
            ("threshold-instrument-widened",
             lambda f: f.update(external_loopback_threshold_dbfs=-60.0)),
            ("loopback-gain-too-high",
             lambda f: f["simulation"].update(echo_path_gain=2.0)),
            ("capture-source-physical",
             lambda f: f["simulation"].update(
                 capture_source="alsa_input.pci-0000_03_00.6.analog-stereo")),
            ("tone-level-gain-mismatch", lambda f: f.update(playback_tone_level=0.9)),
        ]
        for name, mutate in cases:
            with self.subTest(name=name):
                bad = copy.deepcopy(base)
                mutate(bad)
                failed = {c[0] for c in simlib.validate_sim_freeze(bad, formal) if not c[1]}
                self.assertTrue(failed, f"{name} must fail at least one check")


class SimSummaryTest(unittest.TestCase):
    def test_formal_summary_stays_e4_and_simulation_adapts_without_e4_claim(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = {"test": "TEST-BRG-003", "case": "003", "sessions": [
                make_003_session(root, "web"), make_003_session(root, "cli")]}
            formal_summary = lib.evaluate_003(driver, formal_freeze(), root)
            self.assertEqual(formal_summary["env_level"], "E4")
            self.assertEqual(formal_summary["verdict"], "PASS")

            snapshot = copy.deepcopy(formal_summary)
            adapted = simlib.adapt_simulation_summary(
                formal_summary, sim_freeze(), case="003", formal_freeze=formal_freeze())
            self.assertEqual(adapted["env_level"], "E3-sim")
            self.assertEqual(adapted["evidence_level"], "E3")
            self.assertIs(adapted["formal_e4"], False)
            self.assertIs(adapted["simulation"], True)
            self.assertIs(adapted["claims_e4_pass"], False)
            self.assertIs(adapted["claims_pass"], False)
            self.assertEqual(adapted["verdict"], "SIM_PASS")
            self.assertEqual(adapted["verdict_raw"], "PASS")
            self.assertIs(adapted["sim_pass"], True)
            self.assertEqual(adapted["simulation_freeze_dec"], "DEC-P6-013")
            self.assertTrue(adapted["simulation_params"]["playback_sink"])
            self.assertEqual(adapted["measurement"]["stimulus"]["source"],
                             simlib.SIM_STIMULUS_SOURCE_NOTE)
            self.assertNotIn("physical default sink",
                             adapted["measurement"]["stimulus"]["source"])
            self.assertFalse([c for c in adapted["checks"] if not c["ok"]])
            # The formal summary passed in is not mutated.
            self.assertEqual(formal_summary, snapshot)

    def test_007_008_simulation_summary_and_failure_modes(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = make_0708_driver(root, per_level=10)
            formal_summary = lib.evaluate_007_008(driver, formal_freeze(), root)
            adapted = simlib.adapt_simulation_summary(
                formal_summary, sim_freeze(), case="007-008", formal_freeze=formal_freeze())
            self.assertEqual(adapted["verdict"], "SIM_PASS")
            self.assertEqual(adapted["env_level"], "E3-sim")
            self.assertIs(adapted["claims_e4_pass"], False)
            self.assertIsNotNone(adapted["stop_accepted_latency_ms"]["p95"])
            self.assertIsNotNone(adapted["physical_silence_latency_ms"]["p95"])

        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = make_0708_driver(root, per_level=2)
            formal_summary = lib.evaluate_007_008(driver, formal_freeze(), root)
            self.assertEqual(formal_summary["verdict"], "FAIL")
            adapted = simlib.adapt_simulation_summary(
                formal_summary, sim_freeze(), case="007-008", formal_freeze=formal_freeze())
            self.assertEqual(adapted["verdict"], "SIM_FAIL")
            self.assertIs(adapted["sim_pass"], False)

    def test_simulation_with_invalid_freeze_cannot_sim_pass(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = {"test": "TEST-BRG-003", "case": "003", "sessions": [
                make_003_session(root, "web"), make_003_session(root, "cli")]}
            formal_summary = lib.evaluate_003(driver, formal_freeze(), root)
            bad = sim_freeze()
            bad["thresholds"]["BRG-007"]["p95_ms_max"] = 60.0
            adapted = simlib.adapt_simulation_summary(
                formal_summary, bad, case="003", formal_freeze=formal_freeze())
            self.assertEqual(adapted["verdict"], "SIM_FAIL")
            failed = {c["name"] for c in adapted["checks"] if not c["ok"]}
            self.assertIn("sim-thresholds-not-widened", failed)

    def test_smoke_simulation_is_info_never_pass(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = make_0708_driver(root, per_level=1)
            formal_summary = lib.evaluate_smoke(driver, formal_freeze(), root)
            adapted = simlib.adapt_simulation_summary(
                formal_summary, sim_freeze(), case="smoke", formal_freeze=formal_freeze())
            self.assertEqual(adapted["env_level"], "E3-sim")
            self.assertEqual(adapted["verdict"], "SIM_INFO")
            self.assertIs(adapted["smoke"], True)
            self.assertIs(adapted["claims_pass"], False)
            self.assertIs(adapted["claims_e4_pass"], False)


class SimExtendedCasesTest(unittest.TestCase):
    def test_sim_freeze_carries_v10_unchanged_and_rejects_widening(self):
        sim = sim_freeze()
        formal = formal_freeze()
        self.assertIn("v10", sim)
        self.assertEqual(sim["v10"]["thresholds"], V10_FORMAL["thresholds"])
        self.assertEqual(sim["v10"]["samples"], V10_FORMAL["samples"])
        self.assertEqual(sim["v10"]["tts_playback"], V10_FORMAL["tts_playback"])
        checks = simlib.validate_sim_freeze(sim, formal)
        self.assertEqual([c for c in checks if not c[1]], [])
        mutations = [
            ("001-threshold",
             lambda f: f["v10"]["thresholds"]["BRG-001"].update(interruptions_per_10min_max=2)),
            ("002-p95",
             lambda f: f["v10"]["thresholds"]["BRG-002"].update(p95_ms_max=400.0)),
            ("002-miss",
             lambda f: f["v10"]["thresholds"]["BRG-002"].update(miss_rate_max=0.2)),
            ("001-samples",
             lambda f: f["v10"]["samples"]["BRG-001"].update(round_seconds=300)),
            ("002-samples",
             lambda f: f["v10"]["samples"]["BRG-002"].update(interruptions=49)),
            ("009-samples",
             lambda f: f["v10"]["samples"]["BRG-009"].update(min_playback_seconds=3600)),
            ("010-cells",
             lambda f: f["v10"]["samples"]["BRG-010"].update(cells_total=59)),
            ("missing-v10", lambda f: f.pop("v10")),
        ]
        for name, mutate in mutations:
            with self.subTest(name=name):
                bad = copy.deepcopy(sim)
                mutate(bad)
                failed = {c[0] for c in simlib.validate_sim_freeze(bad, formal) if not c[1]}
                self.assertTrue(failed, f"{name} must fail at least one check")

    def test_simulation_001_adapts_without_e4_claim(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = make_001_driver(root, [
                [(600.0, False)], [(600.0, False)], [(600.0, False)],
            ])
            summary = lib.evaluate_001(driver, sim_freeze(), root)
            self.assertEqual(summary["verdict"], "PASS")
            adapted = simlib.adapt_simulation_summary(
                summary, sim_freeze(), case="001", formal_freeze=formal_freeze())
            self.assertEqual(adapted["env_level"], "E3-sim")
            self.assertEqual(adapted["evidence_level"], "E3")
            self.assertIs(adapted["formal_e4"], False)
            self.assertIs(adapted["claims_e4_pass"], False)
            self.assertIs(adapted["claims_pass"], False)
            self.assertEqual(adapted["verdict"], "SIM_PASS")
            self.assertEqual(adapted["verdict_raw"], "PASS")
            self.assertIs(adapted["sim_pass"], True)
            self.assertTrue(adapted["measurement"].get("simulation"))
            self.assertIn("software-simulated", adapted["measurement"].get("path", ""))

    def test_continuous_segment_prestart_discontinuity_only_waived_in_simulation(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = make_001_driver(root, [
                [(600.0, False)], [(600.0, False)], [(600.0, False)],
            ])
            seg = driver["rounds"][0]["segments"][0]
            obs_path = root / seg["files"]["observations"]
            rows = [json.loads(line) for line in obs_path.read_text().splitlines()]
            stats = json.loads((root / seg["files"]["stats"]).read_text())
            start_ns = int(stats["playback_started_ns"])
            rows[0]["t_ns"] = start_ns - 500 * 1_000_000
            rows[0]["disc"] = True
            obs_path.write_text("".join(json.dumps(r) + "\n" for r in rows))
            # Simulation: pre-playback disc is disclosed separately only.
            summary = lib.evaluate_001(driver, sim_freeze(), root, simulation=True)
            self.assertEqual(summary["verdict"], "PASS")
            seg_sim = summary["rounds"][0]["segments"][0]
            self.assertEqual(seg_sim["disc_frames"], 0)
            self.assertEqual(seg_sim["prestart_disc_frames"], 1)
            # Formal E4 keeps DEC-P6-009 "capture discontinuity 0" literally.
            formal = lib.evaluate_001(driver, formal_freeze(), root)
            self.assertEqual(formal["verdict"], "FAIL")
            seg_formal = formal["rounds"][0]["segments"][0]
            self.assertEqual(seg_formal["disc_frames"], 1)
            self.assertEqual(seg_formal["prestart_disc_frames"], 1)
            self.assertIn("observation-discontinuity-zero",
                          {c["name"] for c in seg_formal["checks"] if not c["ok"]})
            # A discontinuity inside the playback window still fails in simulation.
            rows[10]["t_ns"] = start_ns + 50 * 1_000_000
            rows[10]["disc"] = True
            obs_path.write_text("".join(json.dumps(r) + "\n" for r in rows))
            sim_window = lib.evaluate_001(driver, sim_freeze(), root, simulation=True)
            self.assertEqual(sim_window["verdict"], "FAIL")
            self.assertEqual(sim_window["rounds"][0]["segments"][0]["disc_frames"], 1)

    def test_simulation_002_accepts_synthetic_sim_takes_only_in_sim_mode(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = make_002_driver(root)
            for trial in driver["trials"]:
                trial["clip"]["synthetic"] = True
            driver["takes_manifest_kind"] = "simulation"
            sim_summary = lib.evaluate_002(driver, sim_freeze(), root, simulation=True)
            self.assertEqual(sim_summary["verdict"], "PASS")
            adapted = simlib.adapt_simulation_summary(
                sim_summary, sim_freeze(), case="002", formal_freeze=formal_freeze())
            self.assertEqual(adapted["verdict"], "SIM_PASS")
            self.assertIs(adapted["claims_e4_pass"], False)
            self.assertIs(adapted["claims_pass"], False)
            self.assertEqual(adapted["measurement"]["stimulus"]["source"],
                             simlib.SIM_STIMULUS_SOURCE_NOTE)

        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = make_002_driver(root)
            for trial in driver["trials"]:
                trial["clip"]["synthetic"] = True
            formal_summary = lib.evaluate_002(driver, formal_freeze(), root)
            self.assertEqual(formal_summary["verdict"], "FAIL")
            self.assertIn("clip-metadata-valid",
                          set(formal_summary["trials"][0]["failed_checks"]))

        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = make_002_driver(root)
            driver["takes_manifest_kind"] = "simulation"
            # A recorded (non-synthetic) manifest must not be accepted as simulation.
            sim_summary = lib.evaluate_002(driver, sim_freeze(), root, simulation=True)
            self.assertEqual(sim_summary["verdict"], "FAIL")
            failed = {c["name"] for c in sim_summary["checks"] if not c["ok"]}
            self.assertIn("all-trials-valid", failed)

    def test_simulation_009_and_010_accept_synthetic_clips_and_sim_spl(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            d9 = make_009_driver(root)
            for clip in d9["clips"]:
                clip["clip"]["synthetic"] = True
            d9["takes_manifest_kind"] = "simulation"
            d9["discarded_attempts"] = [{"id": "s00", "stage": "segment", "reasons": ["disc-1"]}]
            s9 = lib.evaluate_009(d9, sim_freeze(), root, simulation=True)
            self.assertEqual(s9["verdict"], "REPORT")
            self.assertTrue(s9["report_complete"])
            self.assertEqual(s9["discarded_attempts"], d9["discarded_attempts"])
            a9 = simlib.adapt_simulation_summary(
                s9, sim_freeze(), case="009", formal_freeze=formal_freeze())
            self.assertEqual(a9["verdict"], "SIM_PASS")
            self.assertEqual(a9["verdict_raw"], "REPORT")
            self.assertIs(a9["claims_pass"], False)
            self.assertIs(a9["claims_e4_pass"], False)
            self.assertEqual(a9["discarded_attempts"], d9["discarded_attempts"])
            self.assertNotIn("clips_by_bin", a9)
            self.assertIn("failed_checks", a9["segments"][0])
            # Strict formal path still rejects synthetic clips.
            d9_formal = make_009_driver(root / "formal")
            for clip in d9_formal["clips"]:
                clip["clip"]["synthetic"] = True
            self.assertFalse(lib.evaluate_009(d9_formal, formal_freeze(), root / "formal")["report_complete"])

        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            d10 = make_010_driver(root)
            for cell in d10["cells"]:
                cell["clip"]["synthetic"] = True
            d10["takes_manifest_kind"] = "simulation"
            d10["spl"] = {**d10["spl"], "simulation": True, "formal_e4": False,
                          "evidence_level": "E3-sim"}
            s10 = lib.evaluate_010(d10, sim_freeze(), root, simulation=True)
            self.assertEqual(s10["verdict"], "REPORT")
            self.assertTrue(s10["report_complete"])
            a10 = simlib.adapt_simulation_summary(
                s10, sim_freeze(), case="010", formal_freeze=formal_freeze())
            self.assertEqual(a10["verdict"], "SIM_PASS")
            self.assertEqual(a10["verdict_raw"], "REPORT")
            self.assertIs(a10["claims_e4_pass"], False)

        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            d10 = make_010_driver(root)
            for cell in d10["cells"]:
                cell["clip"]["synthetic"] = True
            d10["takes_manifest_kind"] = "simulation"
            # SPL manifest without the simulation marker is not valid sim evidence.
            s10 = lib.evaluate_010(d10, sim_freeze(), root, simulation=True)
            self.assertFalse(s10["report_complete"])
            self.assertIn("spl-simulation-marked",
                          {c["name"] for c in s10["checks"] if not c["ok"]})


class SimulationGateCliTest(unittest.TestCase):
    def _run(self, root, case, driver, *, simulation, freeze_path):
        driver_path = root / "driver.json"
        driver_path.write_text(json.dumps(driver, ensure_ascii=False), encoding="utf-8")
        summary_path = root / "summary.json"
        cmd = [sys.executable, str(BRG_E4_SCRIPT), "--case", case,
               "--driver-json", str(driver_path), "--raw-dir", str(root),
               "--freeze", str(freeze_path), "--summary-out", str(summary_path)]
        if simulation:
            cmd.append("--simulation")
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              cwd=str(REPO_ROOT), timeout=120)
        return proc, summary_path

    def test_sim_driver_without_simulation_flag_is_refused(self):
        for marker in ({"simulation": True}, {"takes_manifest_kind": "simulation"}):
            with self.subTest(marker=marker), tempfile.TemporaryDirectory() as td:
                root = Path(td)
                driver = {"test": "TEST-BRG-003", "case": "003", **marker,
                          "sessions": [make_003_session(root, "web"),
                                       make_003_session(root, "cli")]}
                proc, summary_path = self._run(
                    root, "003", driver, simulation=False, freeze_path=FORMAL_FREEZE_PATH)
                self.assertEqual(proc.returncode, 2, proc.stdout + proc.stderr)
                self.assertIn("REFUSE", proc.stderr)
                self.assertFalse(summary_path.exists())

    def test_formal_driver_with_simulation_flag_is_refused(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = make_0708_driver(root, per_level=1)
            proc, summary_path = self._run(
                root, "007-008", driver, simulation=True, freeze_path=SIM_FREEZE_PATH)
            self.assertEqual(proc.returncode, 2, proc.stdout + proc.stderr)
            self.assertIn("REFUSE", proc.stderr)
            self.assertFalse(summary_path.exists())

    def test_sim_driver_with_simulation_flag_is_adapted_to_e3(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            driver = {"test": "TEST-BRG-003", "case": "003", "simulation": True,
                      "sessions": [make_003_session(root, "web"),
                                   make_003_session(root, "cli")]}
            proc, summary_path = self._run(
                root, "003", driver, simulation=True, freeze_path=SIM_FREEZE_PATH)
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            summary = json.loads(summary_path.read_text(encoding="utf-8"))
            self.assertEqual(summary["env_level"], "E3-sim")
            self.assertEqual(summary["verdict"], "SIM_PASS")


class SimSummaryTrimTest(unittest.TestCase):
    def test_trim_summary_replaces_checks_recursively_and_preserves_scalars(self):
        summary = {
            "case": "010", "env_level": "E3-sim", "n_trials": 1,
            "checks": [{"name": "a", "ok": True, "detail": ""},
                       {"name": "b", "ok": False, "detail": "bad"}],
            "trials": [{"id": "t1", "detected": True,
                        "checks": [{"name": "x", "ok": True, "detail": ""}],
                        "failed_checks": []}],
            "governance": {"default_sink_unchanged": True, "default_source_unchanged": True,
                           "device_volumes_unchanged": False, "foreign_modules_unchanged": True,
                           "residual_own_modules": 0, "residual_sim_nodes": 0,
                           "residual_harness_procs": 0, "driver_rc": 0},
        }
        trimmed = trimlib.ensure_governance_flags(trimlib.trim_summary(summary))
        self.assertEqual(trimmed["checks_summary"], {"total": 2, "passed": 1, "failed": 1})
        self.assertEqual(trimmed["failed_checks"], ["b"])
        self.assertNotIn("checks", trimmed)
        self.assertEqual(trimmed["trials"][0]["checks_summary"],
                         {"total": 1, "passed": 1, "failed": 0})
        self.assertEqual(trimmed["trials"][0]["failed_checks"], [])
        self.assertIs(trimmed["trials"][0]["detected"], True)
        self.assertIs(trimmed["isolation_ok"], False)
        self.assertEqual(trimmed["runner_exit"], 1)

    def test_committed_sim_summaries_are_trimmed_with_governance_flags(self):
        expected = (
            ("sim-001.json", True, 0), ("sim-002.json", True, 0),
            ("sim-003.json", True, 0), ("sim-007-008.json", True, 0),
            ("sim-010.json", False, 1), ("sim-smoke.json", True, 0),
        )
        for name, isolation_ok, runner_exit in expected:
            with self.subTest(name=name):
                path = REPO_ROOT / "evidence" / "p6" / name
                data = json.loads(path.read_text(encoding="utf-8"))
                self.assertEqual(data.get("isolation_ok"), isolation_ok)
                self.assertEqual(data.get("runner_exit"), runner_exit)
                self.assertIn("checks_summary", data)
                self.assertEqual(_find_checks_keys(data), [])
                if name == "sim-002.json":
                    self.assertEqual(len(data["trials"]), 50)
                    self.assertIn("detected", data["trials"][0])
                    self.assertIn("failed_checks", data["trials"][0])
                elif name == "sim-010.json":
                    self.assertEqual(len(data["cells"]), 60)
                    self.assertIn("sentence_id", data["cells"][0])
                    self.assertIn("detection_latency_ms", data["cells"][0])


def _find_checks_keys(obj, prefix=""):
    found = []
    if isinstance(obj, dict):
        for key, value in obj.items():
            if key == "checks" and isinstance(value, list):
                found.append(f"{prefix}.{key}")
            found.extend(_find_checks_keys(value, f"{prefix}.{key}"))
    elif isinstance(obj, list):
        for index, value in enumerate(obj):
            found.extend(_find_checks_keys(value, f"{prefix}[{index}]"))
    return found


class RelinkerPlanTest(unittest.TestCase):
    LISTING_WRONG = """\
alsa_output.pci-0000_03_00.6.analog-stereo:playback_FL
  |<- diis_barge_in_harness:output_FL
alsa_output.pci-0000_03_00.6.analog-stereo:playback_FR
  |<- diis_barge_in_harness:output_FR
alsa_input.pci-0000_03_00.6.analog-stereo:capture_FL
  |-> diis_barge_in_harness:input_FL
alsa_input.pci-0000_03_00.6.analog-stereo:capture_FR
  |-> diis_barge_in_harness:input_FR
diis-sim-playback:playback_FL
diis-sim-playback:playback_FR
diis-sim-mic:monitor_FL
diis-sim-mic:monitor_FR
diis_barge_in_harness:output_FL
  |-> alsa_output.pci-0000_03_00.6.analog-stereo:playback_FL
diis_barge_in_harness:output_FR
  |-> alsa_output.pci-0000_03_00.6.analog-stereo:playback_FR
diis_barge_in_harness:input_FL
  |<- alsa_input.pci-0000_03_00.6.analog-stereo:capture_FL
diis_barge_in_harness:input_FR
  |<- alsa_input.pci-0000_03_00.6.analog-stereo:capture_FR
"""

    LISTING_RIGHT = """\
diis-sim-playback:playback_FL
  |<- diis_barge_in_harness:output_FL
diis-sim-playback:playback_FR
  |<- diis_barge_in_harness:output_FR
diis-sim-mic:monitor_FL
  |-> diis_barge_in_harness:input_FL
diis-sim-mic:monitor_FR
  |-> diis_barge_in_harness:input_FR
diis_barge_in_harness:output_FL
  |-> diis-sim-playback:playback_FL
diis_barge_in_harness:output_FR
  |-> diis-sim-playback:playback_FR
diis_barge_in_harness:input_FL
  |<- diis-sim-mic:monitor_FL
diis_barge_in_harness:input_FR
  |<- diis-sim-mic:monitor_FR
"""

    def test_plan_relinks_only_harness_streams_and_never_foreign_nodes(self):
        actions = simlib.plan_relinks(self.LISTING_WRONG)
        expected = {
            ("disconnect", "diis_barge_in_harness:output_FL",
             "alsa_output.pci-0000_03_00.6.analog-stereo:playback_FL"),
            ("disconnect", "diis_barge_in_harness:output_FR",
             "alsa_output.pci-0000_03_00.6.analog-stereo:playback_FR"),
            ("link", "diis_barge_in_harness:output_FL", "diis-sim-playback:playback_FL"),
            ("link", "diis_barge_in_harness:output_FR", "diis-sim-playback:playback_FR"),
            ("disconnect", "alsa_input.pci-0000_03_00.6.analog-stereo:capture_FL",
             "diis_barge_in_harness:input_FL"),
            ("disconnect", "alsa_input.pci-0000_03_00.6.analog-stereo:capture_FR",
             "diis_barge_in_harness:input_FR"),
            ("link", "diis-sim-mic:monitor_FL", "diis_barge_in_harness:input_FL"),
            ("link", "diis-sim-mic:monitor_FR", "diis_barge_in_harness:input_FR"),
        }
        self.assertEqual(set(actions), expected)
        self.assertEqual([a for a in actions if "null-sink" in a[1] or "null-sink" in a[2]], [])

    def test_plan_relinks_is_noop_when_already_linked_correctly(self):
        self.assertEqual(simlib.plan_relinks(self.LISTING_RIGHT), [])

    def test_plan_relinks_waits_when_harness_ports_absent(self):
        listing = """\
diis-sim-playback:playback_FL
diis-sim-playback:playback_FR
diis-sim-mic:monitor_FL
diis-sim-mic:monitor_FR
"""
        self.assertEqual(simlib.plan_relinks(listing), [])

    def test_plan_relinks_targets_unlinked_sink_ports_omitted_by_pw_link_l(self):
        # `pw-link -l` only lists ports that currently have links: the desired
        # simulation sink/source ports are absent until the first relink.
        listing = """\
alsa_output.pci-0000_03_00.6.analog-stereo:playback_FL
  |<- diis_barge_in_harness:output_FL
diis_barge_in_harness:output_FL
  |-> alsa_output.pci-0000_03_00.6.analog-stereo:playback_FL
diis_barge_in_harness:input_FL
  |<- alsa_input.pci-0000_03_00.6.analog-stereo:capture_FL
"""
        actions = set(simlib.plan_relinks(listing))
        self.assertIn(("link", "diis_barge_in_harness:output_FL",
                       "diis-sim-playback:playback_FL"), actions)
        self.assertIn(("link", "diis-sim-mic:monitor_FL",
                       "diis_barge_in_harness:input_FL"), actions)
        self.assertIn(("disconnect", "alsa_input.pci-0000_03_00.6.analog-stereo:capture_FL",
                       "diis_barge_in_harness:input_FL"), actions)

    def test_sim_links_settled_requires_exact_own_stream_links(self):
        # The playback start gate releases only when all four own-stream links
        # are on the simulation nodes and no foreign link still touches our
        # harness ports (the relink race root cause: WirePlumber's physical
        # route may still be present or be re-applied late).
        self.assertTrue(simlib.sim_links_settled(self.LISTING_RIGHT))
        self.assertFalse(simlib.sim_links_settled(self.LISTING_WRONG))
        # Desired links plus a lingering physical route on our output port.
        both = self.LISTING_RIGHT + """\
alsa_output.pci-0000_03_00.6.analog-stereo:playback_FL
  |<- diis_barge_in_harness:output_FL
"""
        self.assertFalse(simlib.sim_links_settled(both))
        # Ports absent / only simulation nodes listed: not ready yet.
        self.assertFalse(simlib.sim_links_settled("diis-sim-playback:playback_FL\n"))
        # A capture-only route still missing keeps the gate closed.
        partial = """\
diis_barge_in_harness:output_FL
  |-> diis-sim-playback:playback_FL
diis_barge_in_harness:output_FR
  |-> diis-sim-playback:playback_FR
diis_barge_in_harness:input_FL
  |<- diis-sim-mic:monitor_FL
"""
        self.assertFalse(simlib.sim_links_settled(partial))


def make_sim_takes_manifest(root: Path, checklist, *, simulation_overrides=None):
    items = checklist["items"]
    takes = []
    for item in items:
        number = item["id"].rsplit("-", 1)[1]
        filename = f"{item['subset']}-{number}-take01.wav"
        pcm = zlib.synthetic_pcm(item, 48000, 1)
        zlib.write_wav_atomic(root / filename, pcm, 48000, 1)
        info = zlib.wav_info(root / filename)
        takes.append({
            "id": item["id"],
            "subset": item["subset"],
            "category": item["category"],
            "text": item["text"],
            "cue": item["cue"],
            "take": "take01",
            "file": filename,
            "duration_ms": info["duration_ms"],
            "sha256": zlib.sha256_file(root / filename),
            "bytes": info["bytes"],
            "sample_rate": info["sample_rate"],
            "channels": info["channels"],
            "format": "s16le",
            "synthetic": True,
            "capture": {
                "recorded_on": "2026-12-27T09:00:00+08:00",
                "operator": "software-simulation",
                "room": "digital-null-sink-loopback",
                "microphone": "diis-sim-mic null-sink monitor",
                "placement": "simulated near-end injection (linear digital loopback)",
                "distance_m": None,
                "volume": "n/a",
            },
        })
    sim_meta = {
        "simulation": True,
        "evidence_level": "E3",
        "formal_e4": False,
        "tts_synthesis_allowed": True,
        "tts_engine": "ltvox",
        "tts_voice_id": "ltvox-01",
        "tts_style": 1,
        "tts_sample_rate": 48000,
        "generator": {
            "name": "scripts/acceptance/zh-barge-sim-gen.ts",
            "version": "1.0.0",
        },
        "seed": 20261227,
        "params": {"barge_true": {"source": "ltvox_tts"}, "sample_rate": 48000},
    }
    if simulation_overrides:
        sim_meta.update(simulation_overrides)
    return {
        "$schema_ref": zlib.SCHEMA_REF_TAKES,
        "version": 1,
        "generated_on": "2026-12-27",
        "spec_ref": zlib.SPEC_REF,
        "manifest_kind": "simulation",
        "corpus_sha256": checklist["corpus_sha256"],
        "capture_session": {
            "recorded_on": "2026-12-27T09:00:00+08:00",
            "operator": "software-simulation",
            "room": "digital-null-sink-loopback",
            "microphone": "diis-sim-mic null-sink monitor",
            "placement": "simulated near-end injection (linear digital loopback)",
            "playback_sink": zlib.SIM_PLAYBACK_SINK,
            "capture_source": zlib.SIM_CAPTURE_SOURCE,
            "distances_m": [0.0],
            "volume_levels": ["n/a"],
            "batch_id": "zh-barge-sim-test",
            "notes": "simulation only; E3; not human-recorded",
        },
        "simulation": sim_meta,
        "takes": takes,
        "summary": {
            "total": len(takes),
            "per_subset": {"barge-true": 20, "barge-nonvoice": 10, "barge-bg": 10},
            "synthetic": True,
        },
    }


class SimulationCorpusVerifyTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.checklist = json.loads(CHECKLIST_PATH.read_text(encoding="utf-8"))

    def test_simulation_manifest_requires_simulation_flag_and_stays_verified(self):
        tmp = Path(tempfile.mkdtemp(prefix="zh-barge-sim-verify-"))
        try:
            root = tmp / "audio"
            root.mkdir()
            manifest = make_sim_takes_manifest(root, self.checklist)
            checks = zlib.check_takes(manifest, self.checklist, root, allow_simulation=True)
            self.assertEqual([c for c in checks if not c[1]], [])
            strict = zlib.check_takes(manifest, self.checklist, root, allow_simulation=False)
            strict_fails = [name for name, ok, _ in strict if not ok]
            self.assertIn("takes-not-simulation-as-recorded", strict_fails)
            # The smoke flag alone must not accept a simulation manifest.
            smoke_only = zlib.check_takes(manifest, self.checklist, root, allow_synthetic=True)
            self.assertIn("takes-not-simulation-as-recorded",
                          [name for name, ok, _ in smoke_only if not ok])
        finally:
            shutil.rmtree(tmp, ignore_errors=True)

    def test_simulation_metadata_is_checked(self):
        tmp = Path(tempfile.mkdtemp(prefix="zh-barge-sim-meta-"))
        try:
            root = tmp / "audio"
            root.mkdir()
            for overrides, needle in (
                ({"evidence_level": "E4"}, "takes-simulation-metadata"),
                ({"formal_e4": True}, "takes-simulation-metadata"),
                ({"simulation": False}, "takes-simulation-metadata"),
                ({"tts_synthesis_allowed": False}, "takes-simulation-metadata"),
                ({"seed": "not-an-int"}, "takes-simulation-metadata"),
            ):
                with self.subTest(overrides=overrides):
                    manifest = make_sim_takes_manifest(root, self.checklist,
                                                       simulation_overrides=overrides)
                    checks = zlib.check_takes(manifest, self.checklist, root,
                                              allow_simulation=True)
                    self.assertIn(needle, [name for name, ok, _ in checks if not ok])
        finally:
            shutil.rmtree(tmp, ignore_errors=True)

    def test_recorded_manifest_rules_are_not_relaxed_by_simulation_flag(self):
        tmp = Path(tempfile.mkdtemp(prefix="zh-barge-recorded-"))
        try:
            root = tmp / "audio"
            root.mkdir()
            manifest = make_sim_takes_manifest(root, self.checklist)
            manifest["manifest_kind"] = "recorded"
            del manifest["simulation"]
            manifest["summary"]["synthetic"] = False
            for take in manifest["takes"]:
                take["synthetic"] = False
            for key in ("playback_sink", "capture_source"):
                manifest["capture_session"][key] = "synthetic-other"
            names = [name for name, ok, _ in zlib.check_takes(
                manifest, self.checklist, root, allow_simulation=True) if not ok]
            self.assertIn("takes-capture-session", names)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)

    def test_simulation_schema_and_verify_cli(self):
        if jsonschema is None:
            self.skipTest("jsonschema not installed in this interpreter")
        tmp = Path(tempfile.mkdtemp(prefix="zh-barge-sim-cli-"))
        try:
            root = tmp / "audio"
            root.mkdir()
            manifest = make_sim_takes_manifest(root, self.checklist)
            schema = json.loads(zlib.TAKES_SCHEMA_PATH.read_text(encoding="utf-8"))
            validator = jsonschema.Draft202012Validator(schema, format_checker=jsonschema.FormatChecker())
            self.assertEqual([e.message for e in validator.iter_errors(manifest)], [])
            broken = copy.deepcopy(manifest)
            del broken["simulation"]
            self.assertFalse(validator.is_valid(broken))

            takes_path = tmp / "takes.json"
            takes_path.write_text(json.dumps(manifest, ensure_ascii=False), encoding="utf-8")
            env = dict(os.environ)
            ok = subprocess.run(
                [sys.executable, str(VERIFY_SCRIPT), "--takes", str(takes_path),
                 "--audio-root", str(root), "--simulation"],
                capture_output=True, text=True, cwd=str(REPO_ROOT), env=env, timeout=120)
            self.assertEqual(ok.returncode, 0, ok.stdout + ok.stderr)
            self.assertIn("TOTAL_FAIL 0", ok.stdout)
            self.assertIn("PASS takes-simulation-metadata", ok.stdout)
            strict = subprocess.run(
                [sys.executable, str(VERIFY_SCRIPT), "--takes", str(takes_path),
                 "--audio-root", str(root)],
                capture_output=True, text=True, cwd=str(REPO_ROOT), env=env, timeout=120)
            self.assertNotEqual(strict.returncode, 0)
            self.assertIn("FAIL takes-not-simulation-as-recorded", strict.stdout)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    unittest.main()
