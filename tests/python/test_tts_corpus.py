"""P5-V11 (#66) TTS evaluation corpus reproducibility and content contract.

Runs under the repo's plain `python3 -m unittest discover -s tests/python -t .`
from the repository root. jsonschema-dependent checks are skipped when the
module is unavailable (system python); the committed evidence is fully
schema-validated by scripts/acceptance/tts-eval-verify.py in the .venv lane.
"""
import hashlib
import importlib.util
import json
import re
import subprocess
import sys
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CORPUS_PATH = REPO_ROOT / "evidence/tts/corpus/tts-eval-corpus.json"
BUILDER = REPO_ROOT / "scripts/acceptance/tts-eval-build-corpus.py"
sys.path.insert(0, str(REPO_ROOT / "scripts" / "acceptance"))

try:
    import jsonschema  # noqa: F401
except ImportError:  # pragma: no cover
    jsonschema = None


def load_module():
    spec = importlib.util.spec_from_file_location("tts_eval_build_corpus", BUILDER)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class CorpusContentTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest = json.loads(CORPUS_PATH.read_text(encoding="utf-8"))
        cls.items = cls.manifest["items"]
        cls.mod = load_module()

    def test_counts_and_subsets(self):
        self.assertEqual(self.manifest["counts"]["total"], len(self.items))
        self.assertGreaterEqual(self.manifest["counts"]["total"], 100)
        per = {}
        for it in self.items:
            per[it["subset"]] = per.get(it["subset"], 0) + 1
        self.assertEqual(per, {"base": 30, "num": 30, "mix": 30, "proper": 30})
        ids = [it["id"] for it in self.items]
        self.assertEqual(len(ids), len(set(ids)))

    def test_cleaning_rules_keep_corpus_free_of_variables_and_comment_prefixes(self):
        for it in self.items:
            self.assertFalse(it["text"].startswith("#"), it["id"])
            self.assertIsNone(re.search(r"\{[A-Za-z_][A-Za-z0-9_]*\}", it["text"]), it["id"])
            self.assertNotIn("  ", it["text"], it["id"])
        # the documented cleaner drops both patterns when present in a source line
        cleaned = self.mod.clean_lines(
            "# 注释行\n今天的天气不错。\n请把消息转告给{NICKNAME}。\n  带  空格 的行。\n")
        self.assertEqual(cleaned, ["今天的天气不错。", "带 空格 的行。"])

    def test_no_arabic_digits_and_english_only_in_mix(self):
        for it in self.items:
            self.assertIsNone(re.search(r"[0-9０-９]", it["text"]), it["id"])
            words = it["en_words"]
            if it["subset"] == "mix":
                self.assertTrue(1 <= len(words) <= 3, it["id"])
            else:
                self.assertEqual(words, [], it["id"])

    def test_num_subset_uses_hanzi_number_literals(self):
        hanzi_num = set("零一二三四五六七八九十百千万亿两点半")
        flagged = [it for it in self.items if it["subset"] == "num"]
        self.assertEqual(len(flagged), 30)
        for it in flagged:
            self.assertTrue(any(ch in hanzi_num for ch in it["text"]), it["id"])

    def test_base_length_coverage(self):
        base = [it["chars_cjk"] for it in self.items if it["subset"] == "base"]
        self.assertTrue(all(6 <= n <= 40 for n in base), base)
        self.assertLessEqual(min(base), 10)
        self.assertGreaterEqual(max(base), 30)

    def test_sha256_recomputed(self):
        joined = "\n".join(f"{it['id']}\t{it['subset']}\t{it['text']}" for it in self.items)
        self.assertEqual(hashlib.sha256(joined.encode("utf-8")).hexdigest(),
                         self.manifest["corpus_sha256"])
        self.assertRegex(self.manifest["corpus_sha256"], r"^[0-9a-f]{64}$")

    def test_seed_and_source_recorded(self):
        sel = self.manifest["selection"]
        self.assertIsInstance(sel["seed"], int)
        self.assertGreater(sel["seed"], 0)
        self.assertIn("cleaning", sel["method"].lower() + sel["method"])
        self.assertTrue(self.manifest["source"]["name"])

    def test_disjoint_from_asr_test_source_texts(self):
        """docs/21: no reuse of the ASR test corpus texts / RK-11 script sources."""
        tts_norm = set()
        for it in self.items:
            tts_norm.add(re.sub(r"\s+", "", it["text"]))
        asr_texts = []
        for f in sorted((REPO_ROOT / "evidence/asr/corpus").glob("zh-*.json")):
            m = json.loads(f.read_text(encoding="utf-8"))
            asr_texts += [it["ref_text"] for it in m["items"]]
        for src in (REPO_ROOT / "scripts/acceptance/build_asr_corpus.py",):
            if src.is_file():
                asr_texts += re.findall(r'"([^"\n]{8,})"', src.read_text(encoding="utf-8"))
                asr_texts += re.findall(r"'([^'\n]{8,})'", src.read_text(encoding="utf-8"))
        norm = {re.sub(r"\s+", "", t) for t in asr_texts if t.strip()}
        shared = tts_norm & norm
        self.assertEqual(shared, set(), f"reused ASR source texts: {list(shared)[:3]}")


class CorpusReproducibilityTest(unittest.TestCase):
    def test_builder_reproduces_committed_manifest(self):
        proc = subprocess.run(
            [sys.executable, str(BUILDER), "--check"],
            capture_output=True, text=True, cwd=REPO_ROOT)
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)


class SchemaTest(unittest.TestCase):
    def setUp(self):
        if jsonschema is None:
            self.skipTest("jsonschema not installed in this interpreter")

    def _validator(self, schema_file):
        schema = json.loads((REPO_ROOT / "evidence/tts" / schema_file).read_text(encoding="utf-8"))
        jsonschema.Draft202012Validator.check_schema(schema)
        return jsonschema.Draft202012Validator(schema)

    def test_committed_corpus_validates(self):
        v = self._validator("tts-corpus-manifest.schema.json")
        v.validate(json.loads(CORPUS_PATH.read_text(encoding="utf-8")))

    def test_batch_schema_accepts_sample_and_rejects_missing_sha(self):
        v = self._validator("tts-batch-manifest.schema.json")
        sample = {
            "candidate": "ltvox", "corpus_sha256": "a" * 64, "generated_on": "2026-12-26",
            "rtf_mode": "offline", "tool": {"name": "diis-ltvox-selfcheck"},
            "weights": [{"name": "acoustic.shared", "path_ref": "<UPSTREAM_DIR>/models/u16/acoustic.shared",
                         "sha256": "b" * 64, "bytes": 867820}],
            "params": {"voice_id": "ltvox-01", "style": 1, "sample_rate": 16000,
                       "channels": 1, "format": "s16le"},
            "items": [{"id": "tts-base-001", "subset": "base", "status": "ok",
                       "wav_ref": "<EVAL_ROOT>/ltvox/wav/ltvox-01/tts-base-001.wav",
                       "sha256": "c" * 64, "bytes": 114444, "samples": 57200,
                       "sample_rate": 16000, "channels": 1, "format": "s16le",
                       "duration_ms": 3575, "synth_ms": 27.0, "rc": 0}],
            "summary": {"total": 1, "ok": 1, "failed": 0, "audio_seconds": 3.575,
                        "synth_seconds": 0.027, "mean_rtf": 0.0075},
        }
        v.validate(sample)
        broken = dict(sample)
        del broken["corpus_sha256"]
        with self.assertRaises(jsonschema.ValidationError):
            v.validate(broken)
        realtime = dict(sample, rtf_mode="online_synth")
        with self.assertRaises(jsonschema.ValidationError):
            v.validate(realtime)


if __name__ == "__main__":
    unittest.main()
