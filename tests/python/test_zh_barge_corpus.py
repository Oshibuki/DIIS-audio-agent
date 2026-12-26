"""P6-V9 (#78) zh-barge corpus checklist, schema, validator and smoke contract.

Runs under the repo's plain `python3 -m unittest discover -s tests/python -t .`
from the repository root. jsonschema-dependent checks are skipped when the
module is unavailable (system python); scripts/acceptance/zh-barge-verify.py
performs the full schema + audio validation in the .venv lane.
"""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
import wave
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CORPUS_DIR = REPO_ROOT / "evidence/p6/corpus"
MANIFEST_PATH = CORPUS_DIR / "zh-barge.json"
CHECKLIST_SCHEMA = CORPUS_DIR / "zh-barge-checklist.schema.json"
TAKES_SCHEMA = CORPUS_DIR / "zh-barge-takes.schema.json"
RECORD_SCRIPT = REPO_ROOT / "scripts/acceptance/zh-barge-record.py"
VERIFY_SCRIPT = REPO_ROOT / "scripts/acceptance/zh-barge-verify.py"
sys.path.insert(0, str(REPO_ROOT / "scripts" / "acceptance"))

import zh_barge_lib as lib  # noqa: E402

try:
    import jsonschema
except ImportError:  # pragma: no cover
    jsonschema = None


def load_checklist():
    return json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))


def run_cmd(args, env=None, timeout=120):
    return subprocess.run(
        args,
        capture_output=True,
        text=True,
        cwd=str(REPO_ROOT),
        env=env,
        timeout=timeout,
    )


class ChecklistContentTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest = load_checklist()
        cls.items = cls.manifest["items"]

    def test_counts_20_10_10(self):
        self.assertEqual(self.manifest["counts"]["total"], 40)
        self.assertEqual(
            self.manifest["counts"]["per_subset"],
            {"barge-true": 20, "barge-nonvoice": 10, "barge-bg": 10},
        )
        actual = {subset: 0 for subset in lib.SUBSETS}
        for item in self.items:
            actual[item["subset"]] += 1
        self.assertEqual(actual, {"barge-true": 20, "barge-nonvoice": 10, "barge-bg": 10})
        self.assertEqual(len(self.items), 40)

    def test_ids_unique_and_sequential(self):
        ids = [item["id"] for item in self.items]
        self.assertEqual(len(ids), len(set(ids)))
        for subset in lib.SUBSETS:
            prefix = subset[len("barge-"):]
            expected = [f"barge-{prefix}-{number:02d}" for number in range(1, lib.PER_SUBSET[subset] + 1)]
            got = [item["id"] for item in self.items if item["subset"] == subset]
            self.assertEqual(got, expected)

    def test_barge_true_covers_commands_questions_short_words_and_lengths(self):
        true_items = [item for item in self.items if item["subset"] == "barge-true"]
        self.assertEqual(len(true_items), 20)
        self.assertEqual({item["category"] for item in true_items},
                         {"command", "question", "short_word"})
        texts = []
        short_count = 0
        long_count = 0
        for item in true_items:
            self.assertIsInstance(item["text"], str, item["id"])
            self.assertIsNone(item["cue"], item["id"])
            self.assertIsNone(re.search(r"[0-9０-９]", item["text"]), item["id"])
            cjk = len(re.findall(r"[\u4e00-\u9fff]", item["text"]))
            self.assertEqual(item["chars_cjk"], cjk, item["id"])
            self.assertTrue(2 <= item["chars_cjk"] <= 20, item["id"])
            if 2 <= item["chars_cjk"] <= 6:
                short_count += 1
            if 7 <= item["chars_cjk"] <= 20:
                long_count += 1
            texts.append(item["text"])
        self.assertEqual(len(set(texts)), 20)
        self.assertEqual(short_count, 10)
        self.assertEqual(long_count, 10)

    def test_nonvoice_is_ten_with_cough_keyboard_cup_and_door(self):
        items = [item for item in self.items if item["subset"] == "barge-nonvoice"]
        self.assertEqual(len(items), 10)
        self.assertEqual({item["category"] for item in items},
                         {"cough", "keyboard", "cup_clink", "door"})
        for item in items:
            self.assertIsInstance(item["cue"], str, item["id"])
            self.assertIsNone(item["text"], item["id"])
            self.assertIsNone(item["chars_cjk"], item["id"])
        self.assertEqual(len({item["cue"] for item in items}), 10)

    def test_background_is_ten_with_voice_and_tv(self):
        items = [item for item in self.items if item["subset"] == "barge-bg"]
        self.assertEqual(len(items), 10)
        self.assertEqual({item["category"] for item in items}, {"background_voice", "tv"})
        for item in items:
            self.assertIsInstance(item["cue"], str, item["id"])
            self.assertIsNone(item["text"], item["id"])
            self.assertIsNone(item["chars_cjk"], item["id"])
        self.assertEqual(len({item["cue"] for item in items}), 10)

    def test_corpus_sha256_recomputed(self):
        joined = "\n".join(
            f"{item['id']}\t{item['subset']}\t{lib.prompt_of(item)}"
            for item in self.items
        )
        self.assertEqual(hashlib.sha256(joined.encode("utf-8")).hexdigest(),
                         self.manifest["corpus_sha256"])
        self.assertRegex(self.manifest["corpus_sha256"], r"^[0-9a-f]{64}$")

    def test_recording_environment_plan_matches_docs23(self):
        env = self.manifest["recording_environment"]
        self.assertEqual(env["playback_sink"], "alsa_output.pci-0000_03_00.6.analog-stereo")
        self.assertEqual(env["capture_source"], "alsa_input.pci-0000_03_00.6.analog-stereo")
        self.assertIn("HDA", env["playback_condition"])
        self.assertTrue(env["same_batch"])
        self.assertTrue(env["same_room"])
        self.assertTrue(env["same_capture_chain"])
        self.assertTrue(env["adjacent_window"])
        self.assertTrue(env["human_read_only"])
        self.assertFalse(env["tts_synthesis_allowed"])
        self.assertEqual(env["persistent_root"],
                         "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge")
        self.assertFalse(env["persistent_root"].startswith("/tmp"))
        self.assertEqual(env["file_pattern"], "<subset>-<NN>-<take>.wav")
        self.assertIn("P6.5", env["recording_window"])
        self.assertIsNone(env["capture_session"])
        for item in self.items:
            self.assertIsNone(item["duration_ms"], item["id"])
            self.assertIsNone(item["sha256"], item["id"])
            self.assertIsNone(item["capture"], item["id"])

    def test_no_audio_committed(self):
        audio = [
            path.name for path in CORPUS_DIR.rglob("*")
            if path.is_file() and path.suffix.lower() in lib.AUDIO_EXTS
        ]
        self.assertEqual(audio, [])
        self.assertEqual(lib.repo_audio_violations(REPO_ROOT), [])

    def test_semantic_checks_pass_and_tampering_is_rejected(self):
        self.assertEqual([f for f in lib.check_checklist(self.manifest) if not f[1]], [])

        missing_item = json.loads(json.dumps(self.manifest))
        missing_item["items"].pop()
        names = [name for name, ok, _ in lib.check_checklist(missing_item) if not ok]
        self.assertIn("counts-20-10-10", names)

        bad_category = json.loads(json.dumps(self.manifest))
        bad_category["items"][0]["category"] = "cough"
        names = [name for name, ok, _ in lib.check_checklist(bad_category) if not ok]
        self.assertIn("barge-true-coverage", names)

        bad_sha = json.loads(json.dumps(self.manifest))
        bad_sha["corpus_sha256"] = "0" * 64
        names = [name for name, ok, _ in lib.check_checklist(bad_sha) if not ok]
        self.assertIn("corpus-sha256", names)


class SchemaTest(unittest.TestCase):
    def setUp(self):
        if jsonschema is None:
            self.skipTest("jsonschema not installed in this interpreter")
        self.checklist_schema = json.loads(CHECKLIST_SCHEMA.read_text(encoding="utf-8"))
        self.takes_schema = json.loads(TAKES_SCHEMA.read_text(encoding="utf-8"))
        jsonschema.Draft202012Validator.check_schema(self.checklist_schema)
        jsonschema.Draft202012Validator.check_schema(self.takes_schema)
        self.checklist_validator = jsonschema.Draft202012Validator(
            self.checklist_schema, format_checker=jsonschema.FormatChecker()
        )

    def test_checklist_manifest_valid(self):
        manifest = load_checklist()
        self.assertEqual(
            [error.message for error in self.checklist_validator.iter_errors(manifest)], []
        )

    def test_checklist_schema_rejects_bad_shape(self):
        manifest = load_checklist()
        unknown_category = json.loads(json.dumps(manifest))
        unknown_category["items"][0]["category"] = "nonsense"
        self.assertFalse(self.checklist_validator.is_valid(unknown_category))

        missing_prompt = json.loads(json.dumps(manifest))
        missing_prompt["items"][0]["text"] = None
        self.assertFalse(self.checklist_validator.is_valid(missing_prompt))

        wrong_counts = json.loads(json.dumps(manifest))
        wrong_counts["counts"]["per_subset"]["barge-true"] = 19
        self.assertFalse(self.checklist_validator.is_valid(wrong_counts))


class SmokeToolingTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.checklist = load_checklist()

    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="zh-barge-smoke-"))
        self.env = dict(os.environ, XDG_DATA_HOME=str(self.tmp))
        self.root = self.tmp / "diis" / "corpus" / "zh-barge" / "smoke"

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def test_smoke_generates_40_placeholders_resumes_and_rejects_as_recorded(self):
        before_repo = sorted(path.name for path in CORPUS_DIR.iterdir())

        proc = run_cmd([sys.executable, str(RECORD_SCRIPT), "--smoke"], env=self.env)
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
        manifest_path = self.root / "takes-smoke.json"
        self.assertTrue(manifest_path.is_file())
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))

        self.assertEqual(manifest["manifest_kind"], "smoke-synthetic")
        self.assertEqual(manifest["summary"]["total"], 40)
        self.assertEqual(
            manifest["summary"]["per_subset"],
            {"barge-true": 20, "barge-nonvoice": 10, "barge-bg": 10},
        )
        self.assertTrue(manifest["summary"]["synthetic"])
        self.assertEqual(manifest["corpus_sha256"], self.checklist["corpus_sha256"])
        self.assertEqual(len(manifest["takes"]), 40)
        self.assertEqual(len(list(self.root.glob("*.wav"))), 40)
        self.assertEqual(sorted(path.name for path in CORPUS_DIR.iterdir()), before_repo)

        for take in manifest["takes"]:
            self.assertTrue(take["synthetic"])
            self.assertRegex(take["file"], r"^barge-(true|nonvoice|bg)-[0-9]{2}-smoke01\.wav$")
            path = self.root / take["file"]
            self.assertTrue(path.is_file())
            with wave.open(str(path), "rb") as wav:
                self.assertEqual(wav.getsampwidth(), 2)
                self.assertEqual(wav.getnchannels(), take["channels"])
                self.assertEqual(wav.getframerate(), take["sample_rate"])
                frames = wav.getnframes()
            self.assertEqual(take["duration_ms"], int(round(frames * 1000 / take["sample_rate"])))
            self.assertEqual(take["bytes"], path.stat().st_size)
            self.assertEqual(take["sha256"], hashlib.sha256(path.read_bytes()).hexdigest())
            for key in ("recorded_on", "operator", "room", "microphone", "placement",
                        "distance_m", "volume"):
                self.assertIn(key, take["capture"])

        self.assertEqual(
            [f for f in lib.check_takes(manifest, self.checklist, self.root, allow_synthetic=True) if not f[1]],
            [],
        )
        strict_fails = [
            name for name, ok, _ in lib.check_takes(manifest, self.checklist, self.root, allow_synthetic=False)
            if not ok
        ]
        self.assertIn("takes-not-synthetic-as-recorded", strict_fails)

        if jsonschema is not None:
            takes_schema = json.loads(TAKES_SCHEMA.read_text(encoding="utf-8"))
            validator = jsonschema.Draft202012Validator(
                takes_schema, format_checker=jsonschema.FormatChecker()
            )
            self.assertEqual([error.message for error in validator.iter_errors(manifest)], [])
            broken = json.loads(json.dumps(manifest))
            del broken["takes"][0]["capture"]
            self.assertFalse(validator.is_valid(broken))

        # Resume: everything valid is skipped and the manifest is preserved.
        proc2 = run_cmd([sys.executable, str(RECORD_SCRIPT), "--smoke"], env=self.env)
        self.assertEqual(proc2.returncode, 0, proc2.stdout + proc2.stderr)
        self.assertIn("recorded=0 skipped=40", proc2.stdout)
        manifest2 = json.loads(manifest_path.read_text(encoding="utf-8"))
        self.assertEqual(manifest2["takes"], manifest["takes"])

        # Partial resume: deleting one WAV re-records only that take.
        victim = manifest["takes"][10]["file"]
        (self.root / victim).unlink()
        proc3 = run_cmd([sys.executable, str(RECORD_SCRIPT), "--smoke"], env=self.env)
        self.assertEqual(proc3.returncode, 0, proc3.stdout + proc3.stderr)
        self.assertIn("recorded=1 skipped=39", proc3.stdout)
        manifest3 = json.loads(manifest_path.read_text(encoding="utf-8"))
        self.assertEqual(len(manifest3["takes"]), 40)
        self.assertTrue((self.root / victim).is_file())

        status = run_cmd([sys.executable, str(RECORD_SCRIPT), "--status", "--smoke"], env=self.env)
        self.assertEqual(status.returncode, 0, status.stdout + status.stderr)
        self.assertIn("covered=40/40", status.stdout)

        if jsonschema is not None:
            verify = run_cmd([
                sys.executable, str(VERIFY_SCRIPT),
                "--takes", str(manifest_path),
                "--audio-root", str(self.root),
                "--allow-synthetic",
            ], env=self.env)
            self.assertEqual(verify.returncode, 0, verify.stdout + verify.stderr)
            self.assertIn("PASS takes-not-synthetic-as-recorded", verify.stdout)
            strict = run_cmd([
                sys.executable, str(VERIFY_SCRIPT),
                "--takes", str(manifest_path),
                "--audio-root", str(self.root),
            ], env=self.env)
            self.assertNotEqual(strict.returncode, 0)
            self.assertIn("FAIL takes-not-synthetic-as-recorded", strict.stdout)

    def test_real_mode_rejects_temporary_root(self):
        proc = run_cmd([sys.executable, str(RECORD_SCRIPT), "--root", str(self.tmp)])
        self.assertNotEqual(proc.returncode, 0)
        self.assertIn("persistent corpus root must not be under /tmp", proc.stderr)


class VerifyCliTest(unittest.TestCase):
    def setUp(self):
        if jsonschema is None:
            self.skipTest("jsonschema not installed in this interpreter")

    def test_committed_checklist_passes_validator(self):
        proc = run_cmd([sys.executable, str(VERIFY_SCRIPT)])
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
        self.assertIn("PASS checklist-schema", proc.stdout)
        self.assertIn("PASS checklist-counts-20-10-10", proc.stdout)
        self.assertIn("PASS checklist-corpus-sha256", proc.stdout)
        self.assertIn("PASS repo-no-tracked-audio", proc.stdout)
        self.assertIn("TOTAL_FAIL 0", proc.stdout)

    def test_validator_rejects_tampered_manifest(self):
        tmp = Path(tempfile.mkdtemp(prefix="zh-barge-verify-"))
        try:
            bad = load_checklist()
            bad["items"] = bad["items"][:39]
            bad_path = tmp / "zh-barge.json"
            bad_path.write_text(json.dumps(bad, ensure_ascii=False), encoding="utf-8")
            proc = run_cmd([sys.executable, str(VERIFY_SCRIPT), "--manifest", str(bad_path)])
            self.assertNotEqual(proc.returncode, 0)
            self.assertIn("FAIL checklist-schema", proc.stdout)
            self.assertIn("FAIL checklist-counts-20-10-10", proc.stdout)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    unittest.main()
