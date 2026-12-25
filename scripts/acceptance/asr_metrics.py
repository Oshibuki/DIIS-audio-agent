"""ASR evaluation metrics (docs/19 measurement contract).

Everything here consumes observable outputs only: normalised text and the
provider event log. No engine internals are inspected.

CLI:
  python asr_metrics.py cer --ref ref.txt --hyp hyp.txt [--digits hanzi]
  python asr_metrics.py report --events ev.jsonl --refs refs.json [--digits hanzi]
"""
import argparse
import json
import math
import sys
from dataclasses import dataclass, asdict

import asr_normalize


@dataclass(frozen=True)
class CerScore:
    rate: float
    substitutions: int
    deletions: int
    insertions: int
    ref_units: int
    hyp_units: int


def units(text: str, digits: str = "keep") -> list:
    """Chinese counts per character, Latin per whitespace-delimited word.

    Word boundaries are preserved by normalising each whitespace-separated
    segment separately: docs/19 removes whitespace for display, but English is
    scored per word, so the split must happen before normalisation.
    """
    out = []
    for segment in text.split():
        run = []
        for ch in asr_normalize.normalize(segment, digits):
            if ch.isascii() and (ch.isalnum() or ch in "'-"):
                run.append(ch)
                continue
            if run:
                out.append("".join(run))
                run = []
            out.append(ch)
        if run:
            out.append("".join(run))
    return out


def cer(reference: str, hypothesis: str, digits: str = "keep") -> CerScore:
    ref = units(reference, digits)
    hyp = units(hypothesis, digits)
    if not ref:
        return CerScore(0.0 if not hyp else 1.0, 0, 0, len(hyp), 0, len(hyp))

    previous = list(range(len(hyp) + 1))
    for i, r in enumerate(ref, start=1):
        current = [i]
        for j, h in enumerate(hyp, start=1):
            cost = 0 if r == h else 1
            current.append(min(previous[j] + 1, current[j - 1] + 1, previous[j - 1] + cost))
        previous = current
    distance = previous[-1]

    # Recover S/D/I counts with a second pass over the same DP table.
    subs = dels = ins = 0
    i, j = len(ref), len(hyp)
    table = _table(ref, hyp)
    while i > 0 or j > 0:
        if i > 0 and j > 0 and table[i][j] == table[i - 1][j - 1] + (ref[i - 1] != hyp[j - 1]):
            if ref[i - 1] != hyp[j - 1]:
                subs += 1
            i, j = i - 1, j - 1
        elif i > 0 and table[i][j] == table[i - 1][j] + 1:
            dels += 1
            i -= 1
        else:
            ins += 1
            j -= 1
    return CerScore(distance / len(ref), subs, dels, ins, len(ref), len(hyp))


def _table(ref: list, hyp: list) -> list:
    table = [[0] * (len(hyp) + 1) for _ in range(len(ref) + 1)]
    for i in range(len(ref) + 1):
        table[i][0] = i
    for j in range(len(hyp) + 1):
        table[0][j] = j
    for i in range(1, len(ref) + 1):
        for j in range(1, len(hyp) + 1):
            cost = 0 if ref[i - 1] == hyp[j - 1] else 1
            table[i][j] = min(table[i - 1][j] + 1, table[i][j - 1] + 1, table[i - 1][j - 1] + cost)
    return table


def _kind(event: dict) -> str:
    return str(event.get("type", "")).rsplit(".", 1)[-1]


def _text(event: dict, digits: str) -> str:
    return asr_normalize.normalize(str(event.get("text", "")), digits)


def first_partial_latency_ms(events, speech_start_ms: int, digits: str = "keep"):
    """ms from first non-silent audio frame to the first non-empty partial."""
    for event in events:
        if _kind(event) == "partial" and _text(event, digits):
            return int(event["t_ms"]) - speech_start_ms
    return None


def first_partial_position_ms(events, audio_end_ms: int, digits: str = "keep"):
    """First non-empty partial relative to audio end; negative means earlier."""
    for event in events:
        if _kind(event) == "partial" and _text(event, digits):
            return int(event["t_ms"]) - audio_end_ms
    return None


def final_uniqueness(events) -> dict:
    counts = {}
    for event in events:
        kind = _kind(event)
        if kind not in ("final", "error"):
            continue
        bucket = counts.setdefault(str(event.get("utterance_id")), {"final": 0, "error": 0})
        bucket[kind] += 1
    return counts


def crosstalk(events, claimed) -> int:
    claimed = {str(u) for u in claimed}
    return sum(1 for e in events if str(e.get("utterance_id")) not in claimed)


def rtf(cpu_seconds: float, audio_seconds: float) -> float:
    if audio_seconds <= 0:
        raise ValueError("audio_seconds must be positive")
    return cpu_seconds / audio_seconds


def percentile(values, p: float):
    """Linear-interpolated percentile; `p` in [0, 100]. Empty input -> None."""
    ordered = sorted(float(v) for v in values if v is not None)
    if not ordered:
        return None
    if not 0 <= p <= 100:
        raise ValueError("p must be in [0, 100]")
    rank = (len(ordered) - 1) * p / 100.0
    lower = math.floor(rank)
    upper = math.ceil(rank)
    if lower == upper:
        return ordered[lower]
    return ordered[lower] + (ordered[upper] - ordered[lower]) * (rank - lower)


def summarize(values) -> dict:
    """Mean / p50 / p95 used by the latency and RTF report tables."""
    ordered = [float(v) for v in values if v is not None]
    if not ordered:
        return {"count": 0, "mean": None, "p50": None, "p95": None}
    return {
        "count": len(ordered),
        "mean": sum(ordered) / len(ordered),
        "p50": percentile(ordered, 50),
        "p95": percentile(ordered, 95),
    }


def first_char_retention(refs: dict, finals: dict, digits: str = "keep") -> float:
    """Model first-char accuracy: agreement of the final's first character with
    the reference's first character. Reported as an observation, not a pass line.
    """
    if not refs:
        raise ValueError("no references")
    hits = 0
    for utterance_id, reference in refs.items():
        want = asr_normalize.normalize(reference, digits)[:1]
        got = asr_normalize.normalize(str(finals.get(utterance_id, "")), digits)[:1]
        if want and want == got:
            hits += 1
    return hits / len(refs)


def first_char_no_regression(refs: dict, primed: dict, baseline: dict,
                             primed_partials: dict = None,
                             baseline_partials: dict = None,
                             digits: str = "keep") -> dict:
    """TEST-ASR-004 revised criterion (DEC-P4-015, approved 2026-12-25).

    Prime must not degrade the first character relative to the no-prime
    baseline over the same clips: identical final text, identical partial event
    counts, and delta = with-prime accuracy - no-prime accuracy >= 0. The
    vs-reference agreement is reported separately as model first-char accuracy
    with no pass threshold.
    """
    if not refs:
        raise ValueError("no references")
    ids = sorted(refs)
    identical = sum(1 for u in ids if str(primed.get(u, "")) == str(baseline.get(u, "")))
    partials_identical = None
    if primed_partials is not None or baseline_partials is not None:
        pp = primed_partials or {}
        bp = baseline_partials or {}
        partials_identical = sum(1 for u in ids if pp.get(u) == bp.get(u))
    primed_acc = first_char_retention(refs, primed, digits)
    baseline_acc = first_char_retention(refs, baseline, digits)
    delta = primed_acc - baseline_acc
    ok = identical == len(ids) and delta >= 0
    if partials_identical is not None:
        ok = ok and partials_identical == len(ids)
    return {
        "items": len(ids),
        "final_text_identical": identical,
        "partial_count_identical": partials_identical,
        "model_first_char_accuracy_with_prime": primed_acc,
        "model_first_char_accuracy_no_prime": baseline_acc,
        "delta": delta,
        "pass": ok,
    }


def _read_text(path: str) -> str:
    with open(path, encoding="utf-8") as handle:
        return handle.read().strip()


def _read_jsonl(path: str) -> list:
    with open(path, encoding="utf-8") as handle:
        return [json.loads(line) for line in handle if line.strip()]


def main(argv) -> str:
    parser = argparse.ArgumentParser(prog="asr_metrics")
    sub = parser.add_subparsers(dest="command", required=True)

    p_cer = sub.add_parser("cer", help="score one reference/hypothesis pair")
    p_cer.add_argument("--ref", required=True)
    p_cer.add_argument("--hyp", required=True)
    p_cer.add_argument("--digits", default="keep", choices=("keep", "hanzi"))

    p_report = sub.add_parser("report", help="summarise a provider event log")
    p_report.add_argument("--events", required=True)
    p_report.add_argument("--refs", required=True, help="JSON map utterance_id -> reference text")
    p_report.add_argument("--speech-start-ms", type=int, default=0)
    p_report.add_argument("--audio-end-ms", type=int, default=0)
    p_report.add_argument("--digits", default="keep", choices=("keep", "hanzi"))

    args = parser.parse_args(argv)
    payload = {"normalizer_sha256": asr_normalize.script_sha256(), "digits": args.digits}

    if args.command == "cer":
        payload.update(asdict(cer(_read_text(args.ref), _read_text(args.hyp), args.digits)))
    else:
        events = _read_jsonl(args.events)
        with open(args.refs, encoding="utf-8") as handle:
            refs = json.load(handle)
        finals = {
            str(e.get("utterance_id")): e.get("text", "")
            for e in events
            if _kind(e) == "final"
        }
        payload.update({
            "first_partial_latency_ms": first_partial_latency_ms(events, args.speech_start_ms, args.digits),
            "first_partial_position_ms": first_partial_position_ms(events, args.audio_end_ms, args.digits),
            "final_uniqueness": final_uniqueness(events),
            "crosstalk": crosstalk(events, claimed=refs.keys()),
            "first_char_retention": first_char_retention(refs, finals, args.digits),
        })
    return json.dumps(payload, ensure_ascii=False, indent=2)


if __name__ == "__main__":
    print(main(sys.argv[1:]))
