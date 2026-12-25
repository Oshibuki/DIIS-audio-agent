"""Text normalisation for Chinese ASR scoring (docs/19, frozen contract).

Reference and hypothesis text must pass through this same normaliser before
scoring. Rules:
  1. drop all punctuation and whitespace (ASCII, CJK and full-width alike)
  2. lowercase ASCII
  3. optionally rewrite Arabic numerals into their Chinese reading
  4. keep filler words, never merge homophones, never approximate by pinyin

The module hash is reported alongside every score so numbers stay comparable
across runs.
"""
import hashlib
import os
import sys
import unicodedata

_DIGITS = "零一二三四五六七八九"
_UNITS = ("千", "百", "十", "")
_MAX_HANZI = 99_999_999


def _four(n: int) -> str:
    out = ""
    pending_zero = False
    for i, unit in enumerate(_UNITS):
        digit = (n // 10 ** (3 - i)) % 10
        if digit == 0:
            pending_zero = bool(out)
            continue
        if pending_zero:
            out += "零"
            pending_zero = False
        out += _DIGITS[digit] + unit
    return out


def int_to_hanzi(n: int) -> str:
    if n < 0:
        return "负" + int_to_hanzi(-n)
    if n == 0:
        return "零"
    if n < 10:
        return _DIGITS[n]
    if n > _MAX_HANZI:
        return str(n)
    high, low = divmod(n, 10_000)
    out = ""
    if high:
        out += int_to_hanzi(high) + "万"
    if low:
        if high and low < 1000:
            out += "零"
        out += _four(low)
    # 10..19 read as 十/十二..., never 一十/一十二.
    if out.startswith("一十"):
        out = out[1:]
    return out


def _is_dropped(ch: str) -> bool:
    if ch.isspace():
        return True
    return unicodedata.category(ch)[0] in ("P", "Z", "C")


def normalize(text: str, digits: str = "keep") -> str:
    """Normalise one utterance. `digits="hanzi"` rewrites Arabic numerals."""
    if digits not in ("keep", "hanzi"):
        raise ValueError(f"unknown digits mode: {digits}")

    kept = "".join(ch for ch in text if not _is_dropped(ch)).lower()
    if digits == "keep":
        return kept

    out = []
    run = []
    for ch in kept:
        if "0" <= ch <= "9":
            run.append(ch)
            continue
        if run:
            out.append(int_to_hanzi(int("".join(run))))
            run = []
        out.append(ch)
    if run:
        out.append(int_to_hanzi(int("".join(run))))
    return "".join(out)


def script_sha256() -> str:
    with open(os.path.abspath(__file__), "rb") as handle:
        return hashlib.sha256(handle.read()).hexdigest()


if __name__ == "__main__":
    sys.stdout.write(normalize(" ".join(sys.argv[1:])) + "\n")
