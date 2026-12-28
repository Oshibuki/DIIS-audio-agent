"""P5-V12 (#67) interactive blind-listening MOS scoring tool tests.

Runs under the repo's plain `python3 -m unittest discover -s tests/python -t .`
from the repository root. Uses a synthetic fixture blind pack (short sine WAVs +
a tiny mapping/manifest) in a temp dir with --dry-run only: never touches the
real 160-sample pack, the real `<EVAL_ROOT>`, or any physical audio device.
Covers persistence/resume/overwrite, invalid-input re-prompt, unblind summary
math, sha256 gating, and the mapping firewall (scoring never opens mapping.json).
"""
import hashlib
import importlib.util
import io
import json
import math
import shutil
import struct
import sys
import tempfile
import unittest
import wave
from contextlib import ExitStack
from pathlib import Path
from unittest import mock

REPO_ROOT = Path(__file__).resolve().parents[2]
SCRIPT = REPO_ROOT / "scripts/acceptance/tts-blind-score.py"
sys.path.insert(0, str(REPO_ROOT / "scripts" / "acceptance"))


def load_module():
    spec = importlib.util.spec_from_file_location("tts_blind_score", SCRIPT)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


MOD = load_module()

# sorted-order codes -> (candidate, subset, text)
FIXTURE = [
    ("aaaa00", "ltvox-01", "base", "第一条测试句子。"),
    ("aaaa01", "ltvox-01", "base", "第二条测试句子。"),
    ("aaaa02", "ltvox-01", "num", "电话是五零八六。"),
    ("aaaa03", "ltvox-02", "base", "第四条测试句子。"),
    ("aaaa04", "ltvox-02", "base", "第五条测试句子。"),
    ("aaaa05", "ltvox-02", "mix", "打开 config 文件。"),
    ("aaaa06", "melotts", "proper", "请转告张三同志。"),
    ("aaaa07", "melotts", "proper", "会议改到星期三。"),
]
CODES = [c for c, _, _, _ in FIXTURE]
CANDIDATES = ["ltvox-01", "ltvox-02", "melotts"]


def make_sine_wav(path: Path, seconds=0.2, rate=16000, freq=440):
    n = int(seconds * rate)
    data = struct.pack(f"<{n}h", *(int(8000 * math.sin(2 * math.pi * freq * i / rate))
                                   for i in range(n)))
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(data)


class Fixture:
    """Synthetic blind pack + mapping + manifest under a temp eval root."""

    def __init__(self, tmp: Path):
        self.eval_root = tmp / "eval"
        self.pack = self.eval_root / "blind" / "pack"
        self.manifest_path = tmp / "blind-pack-manifest.json"
        mapping = {}
        for i, (code, cand, subset, text) in enumerate(FIXTURE):
            make_sine_wav(self.pack / f"{code}.wav", freq=300 + 60 * i)
            mapping[code] = {
                "candidate": cand, "item_id": f"tts-{subset}-{i:03d}", "subset": subset,
                "text": text, "wav_sha256": "0" * 64,
            }
        mapping_text = json.dumps(mapping, ensure_ascii=False, indent=2, sort_keys=True) + "\n"
        self.mapping_path = self.eval_root / "blind" / "mapping.json"
        self.mapping_path.parent.mkdir(parents=True, exist_ok=True)
        self.mapping_path.write_text(mapping_text, encoding="utf-8")
        codes = sorted(mapping)
        self.manifest = {
            "samples": len(codes), "baseline_texts": 8, "candidates": CANDIDATES,
            "codes": codes,
            "blind_codes_sorted_sha256": hashlib.sha256(
                "\n".join(codes).encode("utf-8")).hexdigest(),
            "mapping_sha256": hashlib.sha256(mapping_text.encode("utf-8")).hexdigest(),
            "pack_dir_masked": "<EVAL_ROOT>/blind/pack/",
            "mapping_file_masked": "<EVAL_ROOT>/blind/mapping.json",
        }
        self.manifest_path.write_text(
            json.dumps(self.manifest, ensure_ascii=False, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")


def spy_open(paths):
    real_open = open

    def spy(file, *a, **k):
        paths.append(str(file))
        return real_open(file, *a, **k)

    return spy


def fake_input_factory(lines):
    it = iter(lines)

    def fake_input(prompt=""):
        try:
            return next(it)
        except StopIteration:
            raise EOFError

    return fake_input


class ToolBase(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.addCleanup(self._tmp.cleanup)
        self.fx = Fixture(self.tmp)
        self.out_md = self.tmp / "blind-mos-summary.md"
        self.out_json = self.tmp / "blind-scores-final.json"

    def run_main(self, lines, open_spy=None):
        """Drive the full CLI (prepare + scoring + auto unblind) with scripted stdin."""
        buf = io.StringIO()
        argv = ["--eval-root", str(self.fx.eval_root), "--manifest", str(self.fx.manifest_path),
                "--dry-run", "--out-md", str(self.out_md), "--out-json", str(self.out_json)]
        with ExitStack() as st:
            st.enter_context(mock.patch("builtins.input", fake_input_factory(lines)))
            st.enter_context(mock.patch("sys.stdout", buf))
            if open_spy is not None:
                st.enter_context(mock.patch("builtins.open", open_spy))
            rc = MOD.main(argv)
        return rc, buf.getvalue()

    def open_store(self):
        questions = MOD.read_json(self.fx.eval_root / "blind" / "questions.json")
        return MOD.ScoreStore(self.fx.eval_root, self.fx.manifest, questions)


class PreparedToolBase(ToolBase):
    def setUp(self):
        super().setUp()
        MOD.prepare_questions(self.fx.eval_root, self.fx.manifest, out=io.StringIO())
        self.q_path = self.fx.eval_root / "blind" / "questions.json"
        self.questions = MOD.read_json(self.q_path)

    def run_session(self, lines):
        store = MOD.ScoreStore(self.fx.eval_root, self.fx.manifest, self.questions)
        out = io.StringIO()
        with mock.patch("builtins.input", fake_input_factory(lines)):
            done = MOD.run_session(self.fx.eval_root, self.fx.manifest, self.questions,
                                   store, ["none"], True, out=out)
        return done, out.getvalue(), store


class QuestionsFirewallTest(PreparedToolBase):
    def test_questions_file_has_no_candidate_or_item_field(self):
        text = self.q_path.read_text(encoding="utf-8")
        for leak in ("candidate", "item_id", "ltvox", "melotts"):
            self.assertNotIn(leak, text, f"questions.json leaked {leak!r}")
        for code in CODES:
            self.assertEqual(set(self.questions[code]), {"subset", "text"})

    def test_prepare_reuses_valid_questions_without_touching_mapping(self):
        opened = []
        with mock.patch("builtins.open", spy_open(opened)):
            MOD.prepare_questions(self.fx.eval_root, self.fx.manifest, out=io.StringIO())
        self.assertFalse([p for p in opened if "mapping.json" in p],
                         "idempotent prepare must not reopen mapping.json")

    def test_prepare_rejects_blind_order_mismatch(self):
        bad = dict(self.fx.manifest, blind_codes_sorted_sha256="0" * 64)
        self.q_path.unlink()
        with self.assertRaises(SystemExit) as cm:
            MOD.prepare_questions(self.fx.eval_root, bad, force=True, out=io.StringIO())
        self.assertIn("盲序", str(cm.exception))


class SessionTest(PreparedToolBase):
    def test_full_session_persists_one_final_integer_per_sample(self):
        done, out, _ = self.run_session(["5,4,清楚", "3", "2,,偏低", "4", "4",
                                        "1,,含糊", "5", "5"])
        self.assertTrue(done, "scoring all 8 must report completion (auto unblind)")
        scores_path = self.fx.eval_root / "blind" / "scores" / "scores.json"
        self.assertTrue(scores_path.is_file())
        blob = json.loads(scores_path.read_text(encoding="utf-8"))
        self.assertEqual(len(blob["samples"]), 8)
        for code in CODES:
            self.assertIsInstance(blob["samples"][code]["score"], int)
            self.assertTrue(blob["samples"][code]["updated_at"])
        self.assertEqual(blob["samples"]["aaaa00"]["naturalness"], 4)
        self.assertEqual(blob["samples"]["aaaa00"]["note"], "清楚")
        self.assertEqual(blob["samples"]["aaaa05"]["note"], "含糊")
        self.assertIsNone(blob["samples"]["aaaa05"]["naturalness"])
        self.assertEqual(blob["samples"]["aaaa02"]["note"], "偏低")
        self.assertIsNone(blob["samples"]["aaaa02"]["naturalness"], "'-' clears naturalness")

    def test_resume_starts_at_first_unscored_and_revisit_overwrites(self):
        self.run_session(["5,2,初记", "3", "q"])
        self.assertEqual(self.open_store().first_unscored_index(), 2)
        done, out, _ = self.run_session(["4", "g 1", "1", "q"])
        self.assertIn("续评：已完成 2/8", out)
        self.assertIn("[3/8]", out)
        self.assertIn("[1/8] 编码 aaaa00", out)
        store = self.open_store()
        # one final integer per sample: overwrite, not stacked history
        self.assertEqual(store.samples["aaaa00"]["score"], 1)
        self.assertEqual(store.samples["aaaa00"]["naturalness"], 2,
                         "omitted optional fields keep their previous value")
        self.assertEqual(store.samples["aaaa00"]["note"], "初记")
        self.assertEqual(store.samples["aaaa02"]["score"], 4)
        self.assertEqual(len(store.samples), 3)
        # "-" clears optional fields explicitly
        self.run_session(["g 1", "1,-,-", "q"])
        store = self.open_store()
        self.assertIsNone(store.samples["aaaa00"]["naturalness"])
        self.assertEqual(store.samples["aaaa00"]["note"], "")

    def test_invalid_inputs_reprompted_and_navigation_commands(self):
        done, out, _ = self.run_session(["0", "abc", "3.5", "3", "s", "r", "p", "6",
                                         "2", "q"])
        self.assertFalse(done)
        store = self.open_store()
        self.assertEqual(store.samples["aaaa00"]["score"], 3)
        # bare 6 (>5) is a jump to sample #6, which then gets scored 2
        self.assertEqual(store.samples["aaaa05"]["score"], 2)
        self.assertGreaterEqual(out.count("非法"), 3)
        self.assertIn("进度: 1/8", out)

    def test_eof_saves_like_quit(self):
        self.run_session(["4", "4"])  # stdin exhausts -> EOFError -> safe save
        self.assertEqual(len(self.open_store().samples), 2)

    def test_stats_and_playback_are_dry_run_only(self):
        done, out, _ = self.run_session(["r", "s", "4", "q"])
        self.assertIn("[dry-run] 播放 aaaa00.wav", out)
        self.assertIn("已记录 aaaa00", out)
        self.assertFalse(done)


class MappingFirewallTest(PreparedToolBase):
    def test_mapping_never_opened_while_scoring_all_but_last(self):
        """#67 映射防火墙：评至 7/8（夹具规模，等价真包 159/160）时 mapping.json
        一次都不得打开，且屏幕文本不出现候选身份。"""
        opened = []
        rc, out = self.run_main(["4"] * 7 + ["q"], open_spy=spy_open(opened))
        hit = [p for p in opened if "mapping.json" in p]
        self.assertFalse(hit, f"scoring phase opened mapping.json: {hit}")
        for leak in ("ltvox", "melotts", "candidate"):
            self.assertNotIn(leak, out.lower(), f"scoring screen leaked {leak!r}")
        self.assertEqual(rc, 0)
        self.assertFalse(self.out_md.exists(), "no unblind summary before full scoring")

    def test_session_survives_mapping_deleted(self):
        aside = self.fx.mapping_path.with_name("mapping.json.aside")
        self.fx.mapping_path.rename(aside)
        try:
            done, out, _ = self.run_session(["4"] * 7 + ["q"])
            self.assertFalse(done)
            self.assertEqual(len(self.open_store().samples), 7)
        finally:
            aside.rename(self.fx.mapping_path)

    def test_mapping_opened_only_after_every_sample_scored(self):
        opened = []
        rc, out = self.run_main(["4"] * 8, open_spy=spy_open(opened))
        hit = [p for p in opened if "mapping.json" in p]
        self.assertTrue(hit, "unblind phase must open mapping.json after full scoring")
        self.assertTrue(self.out_md.is_file())
        self.assertEqual(rc, 0)


class UnblindMathTest(ToolBase):
    def test_summary_math_tables_and_low_list(self):
        # scores chosen so every statistic is hand-checkable
        rc, out = self.run_main(["5,4", "3", "2,-", "4", "4", "1,,糊", "5,5", "5"])
        self.assertEqual(rc, 0)
        store = self.open_store()
        result = MOD.build_summary(self.fx.eval_root, self.fx.manifest, store)
        table = result["table"]
        o1 = table["ltvox-01"]["overall"]  # 5,3,2
        self.assertAlmostEqual(o1["mean"], 10 / 3, places=10)
        self.assertEqual((o1["n"], o1["min"], o1["low"]), (3, 2, 1))
        self.assertAlmostEqual(table["ltvox-01"]["subsets"]["base"]["mean"], 4.0)
        self.assertEqual(table["ltvox-01"]["subsets"]["base"]["min"], 3)
        o2 = table["ltvox-02"]["overall"]  # 4,4,1
        self.assertAlmostEqual(o2["mean"], 3.0, places=10)
        self.assertEqual((o2["n"], o2["min"], o2["low"]), (3, 1, 1))
        om = table["melotts"]["overall"]  # 5,5
        self.assertAlmostEqual(om["mean"], 5.0)
        self.assertEqual((om["n"], om["min"], om["low"]), (2, 5, 0))
        low = {(r["code"], r["candidate"], r["item_id"]) for r in result["low"]}
        self.assertEqual(low, {("aaaa02", "ltvox-01", "tts-num-002"),
                               ("aaaa05", "ltvox-02", "tts-mix-005")})
        md = self.out_md.read_text(encoding="utf-8")
        self.assertIn("4.00 (n=2, min=3)", md)   # ltvox-01 base
        self.assertIn("4.00 (n=2, min=4)", md)   # ltvox-02 base
        self.assertIn("1.00 (n=1, min=1)", md)   # ltvox-02 mix
        self.assertIn("待填根因", md)             # aaaa02 has no note
        self.assertIn("数据事实：未达标", md)      # ltvox-01 3.33 / ltvox-02 3.0
        self.assertIn("数据事实：达标", md)       # melotts 5.0
        self.assertNotIn("选型结论：", md)
        final = json.loads(self.out_json.read_text(encoding="utf-8"))
        self.assertEqual(len(final["samples"]), 8)
        self.assertEqual(final["blind_codes_sorted_sha256"],
                         self.fx.manifest["blind_codes_sorted_sha256"])
        self.assertEqual(final["samples"]["aaaa00"]["index"], 1)

    def test_incomplete_scores_block_unblind(self):
        self.run_main(["4", "4", "q"])
        store = self.open_store()
        with self.assertRaises(SystemExit) as cm:
            MOD.build_summary(self.fx.eval_root, self.fx.manifest, store)
        self.assertIn("未评", str(cm.exception))

    def test_tampered_mapping_sha_blocks_unblind(self):
        self.run_main(["4"] * 8)
        self.fx.mapping_path.write_text('{"tampered": true}\n', encoding="utf-8")
        store = self.open_store()
        with self.assertRaises(SystemExit) as cm:
            MOD.build_summary(self.fx.eval_root, self.fx.manifest, store)
        self.assertIn("sha256", str(cm.exception))

    def test_progress_from_foreign_pack_refused(self):
        self.run_main(["4", "q"])
        bad_manifest = dict(self.fx.manifest, blind_codes_sorted_sha256="0" * 64)
        with self.assertRaises(SystemExit) as cm:
            MOD.ScoreStore(self.fx.eval_root, bad_manifest, self.fx.manifest["codes"] and {})
        self.assertIn("盲序", str(cm.exception))


class PlayerTest(unittest.TestCase):
    def test_auto_prefers_pw_play(self):
        with mock.patch.object(shutil, "which", lambda x: f"/usr/bin/{x}"):
            self.assertEqual(MOD.resolve_player("auto"), ["pw-play"])

    def test_auto_falls_back_to_aplay(self):
        def which(x):
            return "/usr/bin/aplay" if x == "aplay" else None
        with mock.patch.object(shutil, "which", which):
            self.assertEqual(MOD.resolve_player("auto"), ["aplay"])

    def test_missing_player_errors(self):
        with mock.patch.object(shutil, "which", lambda x: None):
            with self.assertRaises(SystemExit):
                MOD.resolve_player("pw-play")


class RealPackSanityTest(unittest.TestCase):
    """Committed real-pack facts only (no <EVAL_ROOT> access, no audio)."""

    def test_real_manifest_blind_order_digest_intact(self):
        manifest = MOD.read_json(MOD.DEFAULT_MANIFEST)
        self.assertEqual(manifest["samples"], 160)
        self.assertEqual(len(manifest["codes"]), 160)
        self.assertEqual(hashlib.sha256(
            "\n".join(sorted(manifest["codes"])).encode("utf-8")).hexdigest(),
            manifest["blind_codes_sorted_sha256"], "committed blind-order digest drifted")

    def test_rater_help_lines_hide_candidates(self):
        text = "\n".join(MOD.HELP_LINES).lower()
        for leak in ("ltvox", "melotts", "mapping"):
            self.assertNotIn(leak, text)


if __name__ == "__main__":
    unittest.main()
