"""Unit tests for the ASR evaluation tooling (docs/19 measurement contract).

Run: python3 -m unittest discover -s tests/python -t .
"""
import json
import os
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "scripts", "acceptance"))

import asr_metrics  # noqa: E402
import asr_normalize  # noqa: E402


class NormalizeTests(unittest.TestCase):
    def test_strips_punctuation_and_whitespace(self):
        self.assertEqual(asr_normalize.normalize("你好，世界！ Hello, world. "), "你好世界helloworld")

    def test_lowercases_ascii(self):
        self.assertEqual(asr_normalize.normalize("DIIS Audio"), "diisaudio")

    def test_keeps_filler_words(self):
        # docs/19: 语气词不删除
        self.assertEqual(asr_normalize.normalize("嗯，那个…"), "嗯那个")

    def test_digits_to_hanzi_is_opt_in(self):
        self.assertEqual(asr_normalize.normalize("我有3个"), "我有3个")
        self.assertEqual(asr_normalize.normalize("我有3个", digits="hanzi"), "我有三个")

    def test_digits_to_hanzi_handles_teens_and_hundreds(self):
        cases = {
            "0": "零",
            "10": "十",
            "12": "十二",
            "20": "二十",
            "105": "一百零五",
            "1000": "一千",
            "2025": "二千零二十五",
        }
        for arabic, hanzi in cases.items():
            with self.subTest(arabic=arabic):
                self.assertEqual(asr_normalize.normalize(arabic, digits="hanzi"), hanzi)

    def test_script_hash_is_stable_hex(self):
        h = asr_normalize.script_sha256()
        self.assertEqual(len(h), 64)
        int(h, 16)
        self.assertEqual(h, asr_normalize.script_sha256())


class CerTests(unittest.TestCase):
    def test_identical_text_scores_zero(self):
        score = asr_metrics.cer("今天天气不错", "今天天气不错")
        self.assertEqual(score.rate, 0.0)
        self.assertEqual((score.substitutions, score.deletions, score.insertions), (0, 0, 0))

    def test_one_substitution_over_length(self):
        score = asr_metrics.cer("今天天气不错", "今天天气不好")
        self.assertAlmostEqual(score.rate, 1 / 6)
        self.assertEqual(score.substitutions, 1)

    def test_english_counts_words_not_characters(self):
        score = asr_metrics.cer("open the door", "open door")
        self.assertAlmostEqual(score.rate, 1 / 3)
        self.assertEqual(score.deletions, 1)

    def test_mixed_text_uses_chars_for_cjk_words_for_latin(self):
        units = asr_metrics.units("打开 Spotify")
        self.assertEqual(units, ["打", "开", "spotify"])

    def test_empty_reference_with_output_scores_one(self):
        self.assertEqual(asr_metrics.cer("", "嗯").rate, 1.0)

    def test_both_empty_scores_zero(self):
        self.assertEqual(asr_metrics.cer("", "").rate, 0.0)


class EventMetricTests(unittest.TestCase):
    def _events(self):
        return [
            {"type": "asr.partial", "utterance_id": "u1", "revision": 1, "text": "",
             "t_ms": 100, "range": {"start_sample": 0, "end_sample": 1600}},
            {"type": "asr.partial", "utterance_id": "u1", "revision": 2, "text": "你",
             "t_ms": 260, "range": {"start_sample": 0, "end_sample": 3200}},
            {"type": "asr.final", "utterance_id": "u1", "revision": 3, "text": "你好",
             "t_ms": 900, "range": {"start_sample": 0, "end_sample": 8000}},
        ]

    def test_first_partial_ignores_empty_text(self):
        latency = asr_metrics.first_partial_latency_ms(self._events(), speech_start_ms=0)
        self.assertEqual(latency, 260)

    def test_first_partial_position_is_before_audio_end(self):
        pos = asr_metrics.first_partial_position_ms(self._events(), audio_end_ms=1000)
        self.assertEqual(pos, -740)
        self.assertLess(pos, 0)

    def test_final_uniqueness_counts_one_final(self):
        report = asr_metrics.final_uniqueness(self._events())
        self.assertEqual(report["u1"], {"final": 1, "error": 0})

    def test_crosstalk_counts_foreign_utterance_ids(self):
        events = self._events() + [
            {"type": "asr.partial", "utterance_id": "u2", "text": "串", "t_ms": 300},
        ]
        self.assertEqual(asr_metrics.crosstalk(events, claimed={"u1"}), 1)
        self.assertEqual(asr_metrics.crosstalk(self._events(), claimed={"u1"}), 0)

    def test_rtf_is_cpu_over_audio(self):
        self.assertAlmostEqual(asr_metrics.rtf(0.5, 2.0), 0.25)
        with self.assertRaises(ValueError):
            asr_metrics.rtf(0.5, 0.0)

    def test_summarize_reports_mean_and_percentiles(self):
        summary = asr_metrics.summarize([10, 20, 30, 40, 50])
        self.assertEqual(summary["count"], 5)
        self.assertAlmostEqual(summary["mean"], 30.0)
        self.assertAlmostEqual(summary["p50"], 30.0)
        self.assertAlmostEqual(summary["p95"], 48.0)

    def test_summarize_empty_or_none_values(self):
        self.assertEqual(
            asr_metrics.summarize([]),
            {"count": 0, "mean": None, "p50": None, "p95": None},
        )
        self.assertAlmostEqual(asr_metrics.summarize([None, 5])["p50"], 5.0)

    def test_percentile_rejects_out_of_range(self):
        with self.assertRaises(ValueError):
            asr_metrics.percentile([1, 2], 101)

    def test_first_char_retention_compares_first_character(self):
        refs = {"u1": "你好世界", "u2": "打开灯"}
        finals = {"u1": "你号世界", "u2": "打灯"}
        self.assertAlmostEqual(asr_metrics.first_char_retention(refs, finals), 1.0)
        finals_bad = {"u1": "号世界", "u2": "打灯"}
        self.assertAlmostEqual(asr_metrics.first_char_retention(refs, finals_bad), 0.5)


class PrimeNoRegressionTests(unittest.TestCase):
    """TEST-ASR-004 revised criterion (DEC-P4-015, approved 2026-12-25).

    The pass line is "prime does not degrade vs the no-prime baseline over the
    same clips" (identical final text, identical partial counts, delta >= 0),
    not the model's first-character accuracy against the reference.
    """

    def test_identical_runs_pass_even_when_model_accuracy_is_low(self):
        refs = {"u1": "占星", "u2": "台湾"}
        primed = {"u1": "战星", "u2": "他湾"}
        baseline = {"u1": "战星", "u2": "他湾"}
        r = asr_metrics.first_char_no_regression(refs, primed, baseline)
        self.assertTrue(r["pass"])
        self.assertEqual(r["final_text_identical"], 2)
        self.assertAlmostEqual(r["delta"], 0.0)
        self.assertAlmostEqual(r["model_first_char_accuracy_with_prime"], 0.0)

    def test_prime_dropping_the_first_frame_fails(self):
        refs = {"u1": "打开灯", "u2": "你好"}
        primed = {"u1": "开灯", "u2": "你好"}   # first char lost under prime
        baseline = {"u1": "打开灯", "u2": "你好"}
        r = asr_metrics.first_char_no_regression(refs, primed, baseline)
        self.assertFalse(r["pass"])
        self.assertEqual(r["final_text_identical"], 1)
        self.assertLess(r["delta"], 0)

    def test_partial_count_mismatch_fails(self):
        refs = {"u1": "打开灯"}
        primed = {"u1": "打开灯"}
        baseline = {"u1": "打开灯"}
        r = asr_metrics.first_char_no_regression(
            refs, primed, baseline, {"u1": 4}, {"u1": 3})
        self.assertFalse(r["pass"])
        self.assertEqual(r["partial_count_identical"], 0)

    def test_missing_partials_skip_that_clause(self):
        r = asr_metrics.first_char_no_regression({"u1": "好"}, {"u1": "好"}, {"u1": "好"})
        self.assertIsNone(r["partial_count_identical"])
        self.assertTrue(r["pass"])


class FrozenNormalizationEdgeTests(unittest.TestCase):
    """Documents how the frozen normaliser treats messy numeric / Latin text.

    DEC-P4-017: these are known measurement-contract interactions observed in
    the V10 comparison (zh-num decimals/percents/leading zeros, zh-mix
    letter-spaced Latin). Pinning them here keeps the reported CER numbers
    reproducible until a change is signed off.
    """

    def test_hanzi_decimal_and_percent_are_not_readings(self):
        self.assertEqual(asr_normalize.normalize("17.5%", digits="hanzi"), "一百七十五")
        self.assertEqual(asr_normalize.normalize("2.5", digits="hanzi"), "二十五")

    def test_hanzi_leading_zero_collapses(self):
        self.assertEqual(asr_normalize.normalize("001", digits="hanzi"), "一")
        self.assertEqual(asr_normalize.normalize("050", digits="hanzi"), "五十")

    def test_letter_spaced_latin_counts_per_space_delimited_word(self):
        ref = asr_metrics.units("请把 JSON 里的 timestamp 转成日期。")
        hyp = asr_metrics.units("请把 j s o n 里的 t i m e s t a m p 转成日期")
        self.assertEqual(ref[2], "json")
        self.assertEqual(hyp[2:6], ["j", "s", "o", "n"])
        score = asr_metrics.cer("请把 JSON 里的 timestamp 转成日期。",
                               "请把 j s o n 里的 t i m e s t a m p 转成日期")
        self.assertEqual(score.substitutions, 2)
        self.assertEqual(score.insertions, 11)


class CliTests(unittest.TestCase):
    def test_cer_cli_emits_json(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref = os.path.join(tmp, "ref.txt")
            hyp = os.path.join(tmp, "hyp.txt")
            with open(ref, "w", encoding="utf-8") as f:
                f.write("今天天气不错\n")
            with open(hyp, "w", encoding="utf-8") as f:
                f.write("今天天气不好\n")
            out = asr_metrics.main(["cer", "--ref", ref, "--hyp", hyp])
            payload = json.loads(out)
            self.assertAlmostEqual(payload["rate"], 1 / 6)
            self.assertEqual(payload["normalizer_sha256"], asr_normalize.script_sha256())


if __name__ == "__main__":
    unittest.main()
