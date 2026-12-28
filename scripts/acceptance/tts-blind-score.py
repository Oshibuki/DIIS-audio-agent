#!/usr/bin/env python3
"""P5-V12 (#67) interactive terminal blind-listening MOS scoring tool (docs/21 §盲听规程).

Human scoring is the rater's own ear; this tool only drives playback, records the
rater's 1-5 integers, and unblinds once every sample is scored. The AI never
invents or proxies scores (issue #67: MOS 必须真人).

Phases (mapping firewall):
  * prepare   - one-time field split: reads <EVAL_ROOT>/blind/mapping.json ONLY to
    derive questions.json (code -> subset/text, no candidate field ever written);
  * scoring   - the interactive loop NEVER opens mapping.json and never prints a
    candidate name; progress persists atomically to <EVAL_ROOT>/blind/scores/
    after every score, so an interrupted run resumes at the first unscored
    sample (jump back with `g` to revise; one final integer per sample);
  * unblind   - once all samples are scored (auto, or `--unblind`): verifies the
    repo manifest blind-order digest and mapping sha256, then writes
    evidence/tts/blind-mos-summary.md plus evidence/tts/raw/blind-scores-final.json.

Usage: npm run eval:tts:blind-score [-- --eval-root DIR] [--dry-run] [--unblind]
Playback: pw-play preferred, aplay fallback; --dry-run prints instead of playing.
Per sample: play is automatic. Enter score `4` or `4,3,备注` (intelligibility,
optional naturalness 1-5, optional note; `-` clears an optional field, empty
field keeps the previous value). Commands: r replay · n next · p prev · g <N> /
#<N> / bare N(>5) jump · s stats · q save & quit (Ctrl-C / EOF likewise save).
"""
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_MANIFEST = REPO_ROOT / "evidence/tts/raw/blind-pack-manifest.json"
SUBSETS = ("base", "num", "mix", "proper")
ACCEPT_LINE = 3.5  # docs/21 可接受线（主候选清晰可懂度 MOS）
SCORES_DIRNAME = "scores"
QUESTIONS_FILENAME = "questions.json"
SCORES_FILENAME = "scores.json"
SUMMARY_MD = REPO_ROOT / "evidence/tts/blind-mos-summary.md"
FINAL_JSON = REPO_ROOT / "evidence/tts/raw/blind-scores-final.json"

HELP_LINES = (
    "  打分: 整数1-5（1=完全听不懂 … 5=完全清晰自然易懂）；可选 4,3,备注 一次给出自然度与备注",
    "  命令: r 重听 · n 下一条 · p 上一条 · g N / #N 跳到第N条 · s 进度统计 · q 保存退出",
)


# ---------------------------------------------------------------- shared io

def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def read_json(path: Path):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def read_bytes(path: Path) -> bytes:
    with open(path, "rb") as f:
        return f.read()


def write_json_atomic(path: Path, blob: dict) -> str:
    """Serialize canonically, fsync-replace; returns the text written."""
    text = json.dumps(blob, ensure_ascii=False, indent=2, sort_keys=True) + "\n"
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(path.suffix + ".tmp")
    with open(tmp, "w", encoding="utf-8") as f:
        f.write(text)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, path)
    return text


def resolve_eval_root(cli_value) -> Path:
    root = cli_value or os.environ.get(
        "DIIS_TTS_EVAL_ROOT",
        str(Path(os.environ.get("XDG_DATA_HOME", str(Path.home() / ".local/share")))
            / "diis" / "eval" / "tts-p5-v11"))
    return Path(root).expanduser().resolve()


def masked_to_path(masked: str, eval_root: Path) -> Path:
    return Path(str(masked).replace("<EVAL_ROOT>", str(eval_root)))


def now_iso() -> str:
    return time.strftime("%Y-%m-%dT%H:%M:%S%z")


def codes_digest(codes) -> str:
    return sha256_bytes("\n".join(sorted(codes)).encode("utf-8"))


# ---------------------------------------------------------------- prepare

def prepare_questions(eval_root: Path, manifest: dict, force: bool = False,
                      out=sys.stdout) -> Path:
    """Split mapping -> questions (code->{subset,text}); the only phase before
    unblind that reads mapping.json, and it writes no candidate field."""
    q_path = eval_root / "blind" / QUESTIONS_FILENAME
    mapping_path = masked_to_path(manifest["mapping_file_masked"], eval_root)
    if q_path.is_file() and not force:
        questions = read_json(q_path)
        if codes_digest(questions) == manifest["blind_codes_sorted_sha256"]:
            print(f"题目表已存在且盲序校验通过: {q_path}", file=out)
            return q_path
    mapping = read_json(mapping_path)
    codes = sorted(mapping)
    if codes_digest(codes) != manifest["blind_codes_sorted_sha256"]:
        raise SystemExit("盲序校验失败：mapping.json 的编码集与仓内清单 "
                         "blind_codes_sorted_sha256 不一致，拒绝生成题目表")
    pack_dir = masked_to_path(manifest["pack_dir_masked"], eval_root)
    missing = [c for c in codes if not (pack_dir / f"{c}.wav").is_file()]
    if missing:
        raise SystemExit(f"盲包缺文件 {len(missing)} 条（如 {missing[:3]}），先重跑 #66 blindpack")
    if sorted(manifest["codes"]) != codes:
        raise SystemExit("清单 codes 与 mapping 编码集不一致")
    questions = {c: {"subset": mapping[c]["subset"], "text": mapping[c]["text"]}
                 for c in codes}
    write_json_atomic(q_path, questions)
    print(f"题目表已生成（仅子集+文本，无候选字段）: {q_path}（{len(codes)} 条）", file=out)
    return q_path


# ---------------------------------------------------------------- scoring store

class ScoreStore:
    """Incremental JSON on the persistent eval disk; one final integer per sample."""

    def __init__(self, eval_root: Path, manifest: dict, questions: dict):
        self.path = eval_root / "blind" / SCORES_DIRNAME / SCORES_FILENAME
        self.codes = list(manifest["codes"])
        self.digest = manifest["blind_codes_sorted_sha256"]
        self.questions = questions
        if self.path.is_file():
            self.blob = read_json(self.path)
            if self.blob.get("blind_codes_sorted_sha256") != self.digest:
                raise SystemExit(f"进度文件盲序不符: {self.path}（防串包，拒绝续评）")
        else:
            self.blob = {
                "version": 1,
                "generated_by": "scripts/acceptance/tts-blind-score.py",
                "blind_codes_sorted_sha256": self.digest,
                "codes_total": len(self.codes),
                "created_at": now_iso(),
                "samples": {},
            }

    @property
    def samples(self) -> dict:
        return self.blob["samples"]

    def scored(self, code: str) -> bool:
        return code in self.samples

    def first_unscored_index(self) -> int:
        for i, c in enumerate(self.codes):
            if not self.scored(c):
                return i
        return len(self.codes)

    def next_unscored_after(self, idx: int):
        """Forward scan from idx+1, wrapping; None when nothing unscored left."""
        n = len(self.codes)
        for step in range(1, n + 1):
            j = (idx + step) % n
            if not self.scored(self.codes[j]):
                return j
        return None

    def record(self, code: str, score: int, naturalness, note):
        prev = self.samples.get(code, {})
        self.samples[code] = {
            "index": self.codes.index(code) + 1,
            "subset": self.questions[code]["subset"],
            "score": int(score),
            "naturalness": naturalness,
            "note": note,
            "plays": int(prev.get("plays", 0)),
            "updated_at": now_iso(),
        }

    def bump_play(self, code: str):
        if code in self.samples:
            self.samples[code]["plays"] = int(self.samples[code].get("plays", 0)) + 1

    def save(self) -> str:
        self.blob["updated_at"] = now_iso()
        self.blob["scored"] = len(self.samples)
        return write_json_atomic(self.path, self.blob)


# ---------------------------------------------------------------- input parsing

def parse_int_field(token: str, lo: int, hi: int):
    t = token.strip()
    if t == "":
        return None, "keep"
    if t == "-":
        return None, "clear"
    try:
        v = int(t)
    except ValueError:
        return None, "bad"
    if not lo <= v <= hi:
        return None, "range"
    return v, "ok"


def parse_command(raw: str):
    """Returns (action, payload) where action in play/next/prev/jump/stats/quit/
    score/input/bad."""
    line = raw.strip()
    low = line.lower()
    if low == "":
        return "input", None  # bare Enter = keep existing (handled by caller) or replay hint
    if low in ("r", "play"):
        return "play", None
    if low == "n":
        return "next", None
    if low == "p":
        return "prev", None
    if low == "s":
        return "stats", None
    if low == "q":
        return "quit", None
    if low.startswith(("g ", "go ", "jump ")):
        tok = low.split(None, 1)[1]
        if tok.isdigit():
            return "jump", int(tok)
        return "bad", "跳转需要编号，如 g 12"
    if low.startswith("#") and low[1:].isdigit():
        return "jump", int(low[1:])
    if line.isdigit():
        v = int(line)
        if v > 5:  # 1-5 保留给评分；6+ 纯数字视为跳转
            return "jump", v
        return "score", [line, "", ""]
    head = low.split(" ", 1)[0]
    if head.isdigit() and 1 <= int(head) <= 5:
        # 允许 "4 自然度备注"? 否——统一逗号语法，纯空格视为非法以免误触
        return "bad", "请用逗号语法：分数[,自然度[,备注]]，如 4,3,咬字清楚"
    return "score", split_score_fields(line)


def split_score_fields(line: str) -> list:
    parts = line.split(",", 2)
    parts += [""] * (3 - len(parts))
    return parts[:3]


# ---------------------------------------------------------------- playback

def resolve_player(choice: str):
    if choice == "none":
        return None
    order = {"pw-play": ["pw-play"], "aplay": ["aplay"]}.get(
        choice, ["pw-play", "aplay"])
    for exe in order:
        if shutil.which(exe):
            return [exe]
    raise SystemExit(f"未找到播放器（尝试 {order}）；测试/无声环境请加 --dry-run")


def play_current(cmd, wav_path: Path, dry_run: bool, out) -> bool:
    if not wav_path.is_file():
        print(f"  !! 样本文件缺失: {wav_path}", file=out)
        return False
    if dry_run:
        print(f"  [dry-run] 播放 {wav_path.name}（未触碰音频设备）", file=out)
        return True
    if not cmd or cmd[0] == "none":
        print(f"  [player=none] 跳过播放 {wav_path.name}", file=out)
        return True
    proc = subprocess.run(cmd + [str(wav_path)], capture_output=True, text=True)
    if proc.returncode != 0:
        print(f"  !! 播放失败 rc={proc.returncode}: "
              f"{(proc.stderr or proc.stdout).strip()[:160]}", file=out)
        return False
    return True


# ---------------------------------------------------------------- session

def print_stats(store: ScoreStore, out=sys.stdout):
    total = len(store.codes)
    done = len(store.samples)
    scored = [s["score"] for s in store.samples.values()]
    nat = [s["naturalness"] for s in store.samples.values() if s.get("naturalness")]
    per = {s: 0 for s in SUBSETS}
    for c in store.codes:
        if not store.scored(c):
            per[store.questions[c]["subset"]] += 1
    print(f"  进度: {done}/{total} 已评，未评 {total - done} 条（待评 "
          + " ".join(f"{s}:{n}" for s, n in per.items() if n) + "）", file=out)
    if scored:
        print(f"  盲态统计: 可懂度均值 {sum(scored) / len(scored):.2f}"
              + (f"，自然度均值 {sum(nat) / len(nat):.2f}（观察项）" if nat else "")
              + "（盲态汇总，不含候选，对照线见解盲后）", file=out)


def run_session(eval_root: Path, manifest: dict, questions: dict, store: ScoreStore,
                player_cmd, dry_run: bool, out=sys.stdout) -> bool:
    """Interactive loop. Returns True when every sample carries a final score.
    Firewall: this function and everything it calls (except the completion-time
    unblind in main) must never open mapping.json or print a candidate field."""
    codes = store.codes
    total = len(codes)
    pack_dir = masked_to_path(manifest["pack_dir_masked"], eval_root)
    idx = store.first_unscored_index()
    if idx >= total:
        print(f"进度载入：全部 {total} 条已评完。", file=out)
        return True
    if idx > 0:
        print(f"续评：已完成 {idx}/{total} 条，从第 {idx + 1} 条未评样本继续。", file=out)
    print(f"盲听评分（共 {total} 条，映射防火墙：本阶段不读 mapping）。", file=out)
    for line in HELP_LINES:
        print(line, file=out)
    completed = False
    try:
        while True:
            code = codes[idx]
            q = questions[code]
            rec = store.samples.get(code)
            head = (f"[{idx + 1}/{total}] 编码 {code} · 子集 {q['subset']}"
                    + (f" · 已有终稿 {rec['score']}" if rec else ""))
            print("-" * 60, file=out)
            print(head, file=out)
            print(f"  文本: {q['text']}", file=out)
            played = play_current(player_cmd, pack_dir / f"{code}.wav", dry_run, out)
            if played:
                store.bump_play(code)
            while True:
                raw = input(f"  第 {idx + 1} 条 分数/命令> ")
                action, payload = parse_command(raw)
                if action == "play":
                    play_current(player_cmd, pack_dir / f"{code}.wav", dry_run, out)
                    continue
                if action == "stats":
                    print_stats(store, out)
                    continue
                if action == "input":
                    if rec is not None:
                        print("  直接回车保持不变（或按 Enter 重听命令 r）", file=out)
                    else:
                        print("  非法：请输 1-5 整数分，或命令 r/n/p/g N/s/q", file=out)
                    continue
                if action == "next":
                    if idx + 1 < total:
                        idx += 1
                    break
                if action == "prev":
                    idx = max(idx - 1, 0)
                    break
                if action == "jump":
                    if not 1 <= payload <= total:
                        print(f"  编号需在 1..{total}", file=out)
                        continue
                    idx = payload - 1
                    break
                if action == "quit":
                    raise KeyboardInterrupt
                if action == "bad":
                    print(f"  非法输入：{payload}（1-5 整数；1=完全听不懂…5=完全清晰自然易懂）",
                          file=out)
                    continue
                # score path
                score, sm = parse_int_field(payload[0], 1, 5)
                nat, nm = parse_int_field(payload[1], 1, 5)
                note_tok = payload[2].strip()
                if sm == "bad" or sm == "range":
                    print("  非法：可懂度须为 1-5 整数（或命令 r/n/p/g N/s/q）", file=out)
                    continue
                if nm in ("bad", "range"):
                    print("  非法：自然度须为 1-5 整数、留空(保持)或 -(清除)", file=out)
                    continue
                prev = store.samples.get(code, {})
                final_nat = nat
                if nm == "keep":
                    final_nat = prev.get("naturalness")
                if note_tok == "":
                    final_note = prev.get("note", "")
                elif note_tok == "-":
                    final_note = ""
                else:
                    final_note = note_tok
                if sm == "keep":
                    # 纯逗号串（如 ",3"）：保留旧分但旧分可能不存在
                    if prev:
                        store.record(code, prev["score"], final_nat, final_note)
                        print("  已更新（保留原可懂度分）", file=out)
                        break
                    print("  非法：可懂度须为 1-5 整数", file=out)
                    continue
                store.record(code, score, final_nat, final_note)
                store.save()
                print(f"  已记录 {code}: 可懂度 {score}"
                      + (f"，自然度 {final_nat}" if final_nat else "")
                      + (f"，备注「{final_note}」" if final_note else ""), file=out)
                nxt = store.next_unscored_after(idx)
                if nxt is None:
                    completed = len(store.samples) == total
                else:
                    idx = nxt
                break
            if completed:
                print(f"评满 {total} 条，进入解盲汇总。", file=out)
                return True
    except (KeyboardInterrupt, EOFError):
        store.save()
        print(f"\n已安全落盘 {store.path}（已评 {len(store.samples)}/{total} 条，"
              "重启后自动续评）。", file=out)
    return False


# ---------------------------------------------------------------- unblind

def _rel(path: Path) -> str:
    try:
        return str(Path(path).resolve().relative_to(REPO_ROOT))
    except ValueError:
        return str(path)

def mos(rows):
    vals = [r for r in rows if r is not None]
    if not vals:
        return None
    return {"mean": sum(vals) / len(vals), "n": len(vals), "min": min(vals),
            "max": max(vals), "low": sum(1 for v in vals if v <= 2)}


def fmt_cell(stat):
    if not stat:
        return "—"
    return f"{stat['mean']:.2f} (n={stat['n']}, min={stat['min']})"


def build_summary(eval_root: Path, manifest: dict, store: ScoreStore) -> dict:
    """Verify blind order + mapping, join scores with mapping, return stats dict."""
    mapping_path = masked_to_path(manifest["mapping_file_masked"], eval_root)
    mapping_blob = read_bytes(mapping_path)
    if sha256_bytes(mapping_blob) != manifest["mapping_sha256"]:
        raise SystemExit("解盲中止：mapping.json sha256 与仓内清单 mapping_sha256 不符")
    mapping = json.loads(mapping_blob.decode("utf-8"))
    if codes_digest(mapping) != manifest["blind_codes_sorted_sha256"]:
        raise SystemExit("解盲中止：mapping 盲序与清单 blind_codes_sorted_sha256 不符")
    if sorted(store.samples) != sorted(store.codes):
        missing = [c for c in store.codes if c not in store.samples]
        raise SystemExit(f"解盲中止：仍有 {len(missing)} 条未评（如 {missing[:3]}）")
    per = {}
    low_list = []
    for code, sc in store.samples.items():
        m = mapping[code]
        cand, subset = m["candidate"], m["subset"]
        row = {"code": code, "candidate": cand, "item_id": m["item_id"], "subset": subset,
               "text": m["text"], "score": sc["score"],
               "naturalness": sc.get("naturalness"), "note": sc.get("note", ""),
               "updated_at": sc["updated_at"]}
        per.setdefault(cand, {"all": [], "nat": []})
        per[cand]["all"].append(row)
        if row["naturalness"]:
            per[cand]["nat"].append(row["naturalness"])
        if sc["score"] <= 2:
            low_list.append(row)
    low_list.sort(key=lambda r: (r["candidate"], r["item_id"], r["code"]))
    for cand in per:
        for subset in SUBSETS:
            per[cand][subset] = [r["score"] for r in per[cand]["all"] if r["subset"] == subset]
    table = {}
    for cand in manifest["candidates"]:
        rows = per.get(cand, {"all": [], "nat": []})
        t = {"overall": mos([r["score"] for r in rows["all"]]),
             "nat": mos(rows["nat"]),
             "subsets": {s: mos(per.get(cand, {}).get(s, [])) for s in SUBSETS}}
        table[cand] = t
    return {"mapping": mapping, "table": table, "low": low_list,
            "scores_sha256": sha256_bytes(read_bytes(store.path))}


def render_summary_md(manifest: dict, result: dict, eval_root: Path,
                      scored_total: int) -> str:
    table, low = result["table"], result["low"]
    lines = [
        "# P5-V12 盲听 MOS 解盲汇总（工具生成数据事实）",
        "",
        f"> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：{time.strftime('%Y-%m-%d')} ｜ "
        "[索引](../../docs/00-DOCUMENT-INDEX.md)",
        "",
        "**目录**：[说明](#说明) · [校验](#盲序与数据校验) · [总体 MOS](#总体-mos) · "
        "[候选×子集](#候选--子集-mos) · [不可懂清单](#不可懂清单2-分) · [达标线事实](#达标线事实) · [汇总区回填](#汇总区回填)",
        "",
        "## 说明",
        "",
        "- 分数全部来自负责人本人逐条盲听录入（`scripts/acceptance/tts-blind-score.py`，"
        "docs/21 §评分方式：1=完全听不懂…5=完全清晰自然易懂；自然度为观察项不设线）。",
        f"- 盲包 {manifest['samples']} 条（基准文本 {manifest['baseline_texts']} × 候选 "
        f"{len(manifest['candidates'])}），评满 {scored_total} 条后按仓内清单解盲。",
        "- 本文件只陈述数据事实；主推荐声线与 OQ-12 选型结论归 #67 定稿人，工具不代做结论。",
        "",
        "## 盲序与数据校验",
        "",
        f"- 盲序 codes sha256：`{manifest['blind_codes_sorted_sha256']}`（校验一致）",
        f"- mapping.json sha256：`{manifest['mapping_sha256']}`（解盲前校验一致）",
        f"- 分数持久盘文件 `<EVAL_ROOT>/blind/scores/{SCORES_FILENAME}` sha256："
        f"`{result['scores_sha256']}`",
        "- 仓内分数终稿：[raw/blind-scores-final.json](raw/blind-scores-final.json)",
        "",
        "## 总体 MOS",
        "",
        "| 候选 | 可懂度 MOS | 样本数 | 最低分 | ≤2 分数 | 自然度（观察） |",
        "|---|---|---|---|---|---|",
    ]
    for cand in manifest["candidates"]:
        t = table[cand]
        o, n = t["overall"], t["nat"]
        if o is None:
            lines.append(f"| {cand} | — | 0 | — | 0 | — |")
            continue
        lines.append(
            f"| {cand} | {o['mean']:.2f} | {o['n']} | {o['min']} | {o['low']} | "
            + (f"{n['mean']:.2f} (n={n['n']})" if n else "—") + " |")
    lines += [
        "",
        "## 候选 × 子集 MOS",
        "",
        "| 候选 | " + " | ".join(SUBSETS) + " |",
        "|---|" + "---|" * len(SUBSETS),
    ]
    for cand in manifest["candidates"]:
        cells = [fmt_cell(table[cand]["subsets"][s]) for s in SUBSETS]
        lines.append(f"| {cand} | " + " | ".join(cells) + " |")
    lines += [
        "",
        f"单元格格式：均值 (n=评分数, min=最低分)。docs/21 要求各声线最低分与"
        f"≤2 分样本清单如实披露，严禁隐藏低分或把均值凑到 {ACCEPT_LINE}。",
        "",
        "## 不可懂清单（≤2 分）",
        "",
    ]
    if low:
        lines += ["| 盲码 | 候选 | item_id | 子集 | 可懂度 | 自然度 | 文本（截 24 字） | 备注 |",
                  "|---|---|---|---|---|---|---|---|"]
        for r in low:
            note = r["note"].replace("|", "\\|") or "待填根因"
            lines.append(f"| `{r['code']}` | {r['candidate']} | {r['item_id']} | {r['subset']} "
                         f"| {r['score']} | {r['naturalness'] or '—'} "
                         f"| {r['text'][:24]} | {note} |")
        lines += ["", "「待填根因」行由 #67 定稿人复听后回填。"]
    else:
        lines.append("本次无 ≤2 分样本。")
    lines += ["", "## 达标线事实", ""]
    for cand in manifest["candidates"]:
        o = table[cand]["overall"]
        if o is None:
            lines.append(f"- {cand}：本次无评分样本（如实披露）。")
            continue
        verdict = "达标" if o["mean"] >= ACCEPT_LINE else "未达标"
        tag = "LtVox 主候选之一" if cand.startswith("ltvox") else "第二候选"
        lines.append(f"- {cand}（{tag}）：可懂度 MOS {o['mean']:.2f}，对照 {ACCEPT_LINE} 线 → "
                     f"**数据事实：{verdict}**（选型结论归 #67 定稿人）。")
    lines += [
        "",
        "## 汇总区回填",
        "",
        "- 听评人：＿＿＿＿（负责人本人）　日期：＿＿＿＿",
        "- 对应答题表：[blind-answer-sheet.md](blind-answer-sheet.md) 汇总区；本 md 为其解盲后数值化回填。",
        "- 原始样本与映射留在持久盘 `<EVAL_ROOT>/blind/`（不入库）；仓内仅本汇总与分数终稿 JSON，无音频。",
        "",
    ]
    return "\n".join(lines)


def unblind_and_summarize(eval_root: Path, manifest: dict, questions: dict,
                          out=sys.stdout, summary_md: Path = SUMMARY_MD,
                          final_json: Path = FINAL_JSON) -> int:
    store = ScoreStore(eval_root, manifest, questions)
    result = build_summary(eval_root, manifest, store)
    md = render_summary_md(manifest, result, eval_root, len(store.samples))
    summary_md.parent.mkdir(parents=True, exist_ok=True)
    with open(summary_md, "w", encoding="utf-8") as f:
        f.write(md)
    final = {
        "version": 1,
        "source": f"<EVAL_ROOT>/blind/scores/{SCORES_FILENAME}",
        "scored_by": "项目负责人本人（tts-blind-score.py 交互录入）",
        "blind_codes_sorted_sha256": manifest["blind_codes_sorted_sha256"],
        "mapping_sha256": manifest["mapping_sha256"],
        "samples": {
            c: {"index": store.codes.index(c) + 1, "score": v["score"],
                "naturalness": v.get("naturalness"), "note": v.get("note", ""),
                "plays": v.get("plays", 0), "updated_at": v["updated_at"]}
            for c, v in sorted(store.samples.items())},
    }
    write_json_atomic(final_json, final)
    print(f"解盲汇总已写入 {_rel(summary_md)}", file=out)
    print(f"分数终稿已入库 {_rel(final_json)}", file=out)
    for cand in manifest["candidates"]:
        o = result["table"][cand]["overall"]
        if o is None:
            print(f"  {cand}: 无样本", file=out)
            continue
        print(f"  {cand}: MOS {o['mean']:.2f} (n={o['n']}, min={o['min']}, ≤2×{o['low']})",
              file=out)
    return 0


# ---------------------------------------------------------------- main

def main(argv) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--eval-root", default=None,
                    help="默认 $DIIS_TTS_EVAL_ROOT 或 XDG 数据目录下 tts-p5-v11")
    ap.add_argument("--manifest", default=str(DEFAULT_MANIFEST))
    ap.add_argument("--player", choices=("auto", "pw-play", "aplay", "none"), default="auto")
    ap.add_argument("--dry-run", action="store_true", help="不触碰音频设备，只打印播放动作")
    ap.add_argument("--prepare", action="store_true", help="仅生成题目表后退出")
    ap.add_argument("--unblind", action="store_true", help="仅执行解盲汇总（需已评满）")
    ap.add_argument("--force-prepare", action="store_true")
    ap.add_argument("--out-md", default=None, help="覆盖汇总 md 输出路径（自测/暂存用）")
    ap.add_argument("--out-json", default=None, help="覆盖分数终稿 json 输出路径")
    args = ap.parse_args(argv)

    eval_root = resolve_eval_root(args.eval_root)
    manifest = read_json(Path(args.manifest))
    out_md = Path(args.out_md) if args.out_md else SUMMARY_MD
    out_json = Path(args.out_json) if args.out_json else FINAL_JSON
    if args.unblind:
        prepare_questions(eval_root, manifest)
        questions = read_json(eval_root / "blind" / QUESTIONS_FILENAME)
        return unblind_and_summarize(eval_root, manifest, questions,
                                     summary_md=out_md, final_json=out_json)
    prepare_questions(eval_root, manifest, force=args.force_prepare)
    questions = read_json(eval_root / "blind" / QUESTIONS_FILENAME)
    if sorted(questions) != sorted(manifest["codes"]):
        raise SystemExit("题目表与清单盲序不符，请加 --force-prepare 重建")
    store = ScoreStore(eval_root, manifest, questions)
    cmd = None if args.dry_run else resolve_player(args.player)
    if cmd is None and not args.dry_run:
        cmd = resolve_player(args.player)
    done = run_session(eval_root, manifest, questions, store,
                       cmd if cmd else ["none"], args.dry_run)
    if done:
        return unblind_and_summarize(eval_root, manifest, questions,
                                     summary_md=out_md, final_json=out_json)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
