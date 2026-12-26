#!/usr/bin/env python3
"""P5-V11 (#66) Chinese TTS evaluation corpus builder (docs/21 §评测文本集构成).

Authoring contract:
  * Pure self-authored Chinese texts (four frozen subsets base/num/mix/proper,
    30 sentences each). NOT derived from the P4 ASR test source texts or the
    RK-11 LtVox challenge-audio scripts (docs/21 forbids the TTS->ASR circular
    self-reference).
  * Cleaning rules applied to the raw source blocks below, in order:
      1. drop comment lines whose first character is '#';
      2. drop any line containing a {VARIABLE}-style template token
         (dynamic placeholders must not enter a frozen static corpus);
      3. collapse inner whitespace and strip the ends.
    The cleaned corpus must contain no '#' prefix and no '{...}' token; the
    unit tests in tests/python/test_tts_corpus.py re-check this.
  * Selection is frozen: SEED is recorded in the manifest and drives the
    downstream blind-pack subsampling; sentence order is the authored order.
  * Output is deterministic (fixed date, sorted keys): re-running this script
    must reproduce the committed manifest byte-for-byte (--check verifies).

Subset conventions (docs/21):
  base   6-40 CJK chars, daily speech, long multi-clause coverage.
  num    quantity/date/time/ordinal/percent/phone, numbers written as Chinese
         characters ONLY (no Arabic digits) to avoid normalization ambiguity.
  mix    Chinese-English technical sentences, 1-3 English words each; every
         English word is covered by the MeloTTS lexicon (OOV pre-check is
         recorded by tts-eval-melotts-batch.py before formal evaluation).
  proper common polyphone groups and personal/place names.

Usage:
  python3 scripts/acceptance/tts-eval-build-corpus.py            # write manifest
  python3 scripts/acceptance/tts-eval-build-corpus.py --check    # verify only
"""
import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
OUT_DEFAULT = REPO_ROOT / "evidence/tts/corpus/tts-eval-corpus.json"

SEED = 20261226
GENERATED_ON = "2026-12-26"  # frozen for byte-reproducibility
SCHEMA_ID = "https://diis.invalid/schemas/tts/tts-corpus-manifest.schema.json"

SUBSETS = ("base", "num", "mix", "proper")
PER_SUBSET = 30

# Raw authored blocks. Lines starting with '#' are metadata comments; lines
# carrying {NICKNAME}-style tokens are draft leftovers the cleaner must drop
# (they are kept here deliberately so the cleaning rule is exercised on every
# regeneration, not just asserted in tests).
RAW_BASE = """\
# base 子集：日常口语短句与中长句，长度覆盖 6-40 汉字
水开了，先倒一杯吧。
今天的汤有点咸。
我马上就到，你再等我五分钟。
外面下雨了，记得把阳台上的衣服收进来。
晚上想吃火锅，你问问他们也来不来。
这条路早高峰特别堵，咱们还是坐地铁去吧。
钥匙放在门口鞋柜的第二层，你走的时候顺手带走。
妈妈今天生日，我订的蛋糕下午送到，你记得在楼下接一下快递员，别让他在门口干等。
睡了吗？没事，就是突然想跟你说说话。
新买的外套袖子有点长，明天拿去改一下。
你先去占座，我买杯咖啡就来。
这家面馆的牛肉面分量很足，两个人点一碗就够了，再多点反而浪费。
别站在风口里吹头发，回头该头疼了。
快递放驿站就行，我下班顺路去取。
电影七点半开演，我们六点半在影院门口见，太早了也没地方坐。
{NICKNAME}，你把这份材料打印三份带给{BOSS}，记住要双面打印。
这盆花三天没浇水了，叶子都垂下来了。
我手机快没电了，你有充电宝吗？
周末去郊外走走吧，老待在家里人都要发霉了。
菜市场的草莓挺新鲜，就是价格比上个月贵了不少，老板说最近总下雨，路不好走。
小声点，隔壁还在午休呢。
你先把外套脱了，进屋喝口热水再走。
这道数学题我算了三遍还是不对，你去问问老师到底哪一步出了问题。
明天大降温，你把厚被子翻出来晒一晒。
电梯坏了，我们爬楼梯吧，就当锻炼身体了。
饭好了，洗洗手准备吃饭，别一边看手机一边吃。
他的普通话说得不太流利，但我能听懂。
雨停了，天边出现了一道彩虹，楼下的孩子们都跑出来看。
票我已经订好了，出发前一天把行李收一收。
{TIME}提醒我下午去医院拿体检报告，记得带上医保卡。
这张桌子太重了，一个人根本搬不动，等小李来了再一起抬过去。
我到了，你在几楼？
"""

RAW_NUM = """\
# num 子集：数量/日期/时间/序号/百分比/电话号码，数字一律汉字字面书写
现在是下午三点十五分。
会议改到了明天上午九点半，你可别迟到。
这箱苹果一共十二个，称起来有八斤六两。
从家到机场打车要四十五分钟，得花九十八块钱。
我们班一共有四十二个人，男生十九，女生二十三。
任务完成度已经到了百分之八十七点五。
百分之十二点五的税率比前年低了整整两个百分点。
他的期末成绩排在年级第三十六名。
房间号是五零二，上十八楼出了电梯右手边就是。
有事就打我电话，一八六一零零五六七八。
闹钟定在早上六点二十，可我还是没能起来。
这场电影时长两小时十四分钟，中途别刷屏。
一楼超市鸡蛋特价，四块九毛九一斤，我买了三斤八两。
二零二六年三月十二日的火车票我已经候补上了。
高铁还有二十六分钟到站，我们先去检票口排队。
这个月的电费是一百六十三元四角。
从三号楼往西走一百五十米，再上六楼就到了。
体检报告上写着，左眼视力四点八，右眼四点九。
倒数第五排第七个座位是我的，你可别坐错了。
把水烧到一百度只要七分钟，比上个月快了将近一分钟。
这座桥全长两千四百六十八米，主跨一千一百米。
存折上的余额是七万八千九百二十三元五角六分。
比赛门票分三档，最低二百八十元，最贵六百八十八元。
这栋楼一共二十四层，我们公司在第十一层。
快递预计后天下午两点到四点之间送达。
{NICKNAME}订的机票改签费是二百一十五元。
往返机票加酒店一共花了三千六百四十元。
操场跑道一圈四百米，他今天早上跑了六圈半。
这道菜要放盐五克、糖三克，再上锅蒸八分钟。
日历上圈着的日子是十一月七日，星期五。
球队本赛季赢了二十三场，输九场，平两场。
"""

RAW_MIX = """\
# mix 子集：中英混读技术日常句，每句 1-3 个英文词，英文词全部通过 MeloTTS lexicon 预检
这个 agent 每次调用模型都要重新登录，太麻烦了。
帮我把 token 上限调高一点，这段文本实在太长了。
模型输出的 token 数量比预算多了整整三成。
服务端的 session 超时设成两分钟就够了。
这条 pipeline 的第三步总是出现 audio 故障。
每个 request 都要落日志，请求编号别忘了带上。
缓冲区太小，buffer 里的数据写得特别慢。
流式接口的 chunk 大小建议固定为四百八十字节。
播放和采集共用一台 server，压力会有点大。
这份测试数据里 model 的打分普遍偏高。
这个 app 打开首页要等好几秒，体验不好。
语音助手回答 answer 的速度还可以再快一点。
识别服务要把每个 segment 的边界处理干净。
这一轮里第一个 frame 出来得特别慢。
数据量太大，sample 先只取一半来做实验。
服务的 response 平均延迟降到了三百毫秒左右。
写批处理脚本的时候，别忘了把 input 格式统一。
生成 output 之前要先做一遍完整性检查。
每个 worker 最多同时处理八个任务。
这个 task 的优先级比较高，先跑它再说。
线程开太多反而会拖慢速度，thread 数要控制。
版本更新以后，event 的上报顺序有点乱。
新增的 test 用例全部通过以后就可以合并了。
播放链路上 playback 的缓存水位要盯紧一点。
这段 record 的采样率设置得不太对。
说话速度太快会影响 voice 的听感评分。
词表里的 word 发音和实际听到的差别很大。
这段音频的 quality 还需要人工再听一遍。
把 provider 换掉以后，接口参数基本没动。
缓存 cache 命中率高的时候，响应速度提升非常明显。
"""

RAW_PROPER = """\
# proper 子集：常见多音字词组与人名/地名/专有名词
银行行长今天上午要去总部开会。
重庆的夏天特别热，朋友劝我秋天再去。
这首曲子旋律简单，歌唱家却唱得婉转曲折。
他把接口重新做了重载，老版本的调用方还能接着用。
朝阳小区东门外新开了一家早餐店。
这支合唱队的发挥参差不齐，前半段唱得特别好。
倔强的小明不肯认错，妈妈一时拿他没办法。
我强迫他把伞带上，结果一整天都没下雨。
差劲的服务让这次出差彻底让人失望。
这份材料的落款日期写错了，落在了第二行。
这篇文章写得不得体，编辑把标题改得直白多了。
饭盛好了，盛汤的碗在灶台左边放着呢。
邻居曾爷爷每天早上都去公园打一套太极。
单先生家在单县老家，他平时很少出门。
这次舞会的票人人都有，谁会操作机器谁先上。
他率队出赛，胜率很高，队长却总笑他草率。
水浒传里传下来的故事，至今家喻户晓。
他把琴弦调低了一个调，唱起来舒服多了。
柏油路两旁的柏树今年已经长得很高了。
宿舍楼前的那棵老槐树，听说是几百年前种下的。
车辆可以停靠在湖泊旁边的临时泊位上。
号手吹响了冲锋号，队伍立刻行动起来。
内蒙古的蒙古包冬暖夏凉，别有一番风味。
西藏的布达拉宫值得一生去看一次。
台州的老朋友去年送来一台老式收音机。
音乐爱好者们聚在乐园里，度过了快乐的下午。
这段路长得看不见尽头，队长却还是走得飞快。
薄荷味的薄饼烙得格外薄，一卷就破。
我和他和了面准备煮火锅，大家和和气气的。
杭州的六和塔就立在钱塘江边，塔身是砖木结构。
{NICKNAME}的奶奶是成都人，说话带着很重的四川口音。
"""

_RAW = {
    "base": RAW_BASE,
    "num": RAW_NUM,
    "mix": RAW_MIX,
    "proper": RAW_PROPER,
}

_VAR_RE = re.compile(r"\{[A-Za-z_][A-Za-z0-9_]*\}")
_EN_WORD_RE = re.compile(r"[A-Za-z]+(?:'[A-Za-z]+)?")
_ARABIC_DIGIT_RE = re.compile(r"[0-9０-９]")
_ALLOWED_PUNCT = set("，。、？！：；《》（）")


def clean_lines(raw: str) -> list:
    """Apply the documented cleaning rules to one raw block."""
    out = []
    for line in raw.splitlines():
        stripped = line.strip()
        if not stripped:
            continue
        if stripped.startswith("#"):
            continue  # rule 1: '#' prefix lines are metadata
        if _VAR_RE.search(stripped):
            continue  # rule 2: drop {VARIABLE} template lines
        text = re.sub(r"\s+", " ", stripped).strip()  # rule 3
        out.append(text)
    return out


def cjk_count(text: str) -> int:
    return sum(1 for ch in text if "\u4e00" <= ch <= "\u9fff")


def en_words(text: str) -> list:
    return _EN_WORD_RE.findall(text)


def corpus_sha256(items: list) -> str:
    """Digest over the frozen (id, subset, text) triples in authored order."""
    joined = "\n".join(f"{it['id']}\t{it['subset']}\t{it['text']}" for it in items)
    return hashlib.sha256(joined.encode("utf-8")).hexdigest()


def build_manifest(lexicon_words: set | None = None) -> dict:
    items = []
    notes_by_subset = {}
    for subset in SUBSETS:
        texts = clean_lines(_RAW[subset])
        if len(texts) != PER_SUBSET:
            raise SystemExit(
                f"subset {subset}: cleaned {len(texts)} lines, expected {PER_SUBSET}"
            )
        dropped = sum(
            1
            for ln in _RAW[subset].splitlines()
            if ln.strip() and (ln.strip().startswith("#") or _VAR_RE.search(ln))
        )
        notes_by_subset[subset] = dropped
        for i, text in enumerate(texts, start=1):
            if _VAR_RE.search(text) or text.startswith("#"):
                raise SystemExit(f"cleaning leak in {subset} #{i}: {text}")
            items.append(
                {
                    "id": f"tts-{subset}-{i:03d}",
                    "subset": subset,
                    "text": text,
                    "chars_cjk": cjk_count(text),
                    "en_words": en_words(text),
                }
            )
        # content invariants (docs/21): hanzi-only numbers, no Arabic digits
        # anywhere, English words confined to the mix subset.
        for it in items:
            if _ARABIC_DIGIT_RE.search(it["text"]):
                raise SystemExit(f"Arabic digits are banned corpus-wide: {it['id']}")
            if it["subset"] != "mix" and en_words(it["text"]):
                raise SystemExit(f"English words only allowed in mix: {it['id']}")
        if subset == "mix":
            for it in items:
                if it["subset"] != "mix":
                    continue
                words = [w.lower() for w in en_words(it["text"])]
                if not 1 <= len(words) <= 3:
                    raise SystemExit(f"mix sentence needs 1-3 English words: {it['id']}")
                if lexicon_words is not None:
                    missing = [w for w in words if w not in lexicon_words]
                    if missing:
                        raise SystemExit(f"mix OOV against lexicon: {it['id']} {missing}")
        if subset == "base":
            for it in items:
                if it["subset"] == "base" and it["chars_cjk"] < 6:
                    raise SystemExit(f"base sentence too short: {it['id']}")

    lengths = [it["chars_cjk"] for it in items if it["subset"] == "base"]
    if min(lengths) > 8 or max(lengths) < 30:
        raise SystemExit("base subset must cover short and long sentences (6-40)")
    if max(lengths) > 40:
        raise SystemExit("base sentence exceeds 40 CJK chars")

    return {
        "$schema_ref": SCHEMA_ID,
        "version": 1,
        "generated_on": GENERATED_ON,
        "source": {
            "name": "DIIS self-authored Chinese TTS evaluation corpus (P5-V11)",
            "license": "proprietary-project-texts (internal research use)",
            "authoring": "hand-written for docs/21; no reuse of ASR test sources or RK-11 scripts",
        },
        "selection": {
            "seed": SEED,
            "method": "frozen authored order; cleaning rules: drop '#' comment lines and "
            "lines containing {VARIABLE} tokens; whitespace collapsed",
            "notes": "dropped draft lines per subset: "
            + json.dumps(notes_by_subset, sort_keys=True)
            + "; mix English words were chosen from the MeloTTS lexicon after the OOV pre-check "
            "(PipeWire etc. are lexicon-OOV and were excluded from the frozen set), see "
            "evidence/tts/raw/melotts-oov-check.json",
        },
        "counts": {"total": len(items), "per_subset": {s: PER_SUBSET for s in SUBSETS}},
        "corpus_sha256": None,  # filled below
        "items": items,
    }


def render(manifest: dict) -> str:
    return json.dumps(manifest, ensure_ascii=False, indent=2, sort_keys=True) + "\n"


def main(argv) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", default=str(OUT_DEFAULT))
    ap.add_argument(
        "--lexicon",
        default=None,
        help="optional MeloTTS lexicon.txt; enforces OOV coverage on the mix subset",
    )
    ap.add_argument("--check", action="store_true", help="verify committed file, no write")
    args = ap.parse_args(argv)

    lex = None
    if args.lexicon:
        lex = {
            ln.split(" ", 1)[0].lower()
            for ln in Path(args.lexicon).read_text(encoding="utf-8").splitlines()
            if ln.strip()
        }

    manifest = build_manifest(lex)
    manifest["corpus_sha256"] = corpus_sha256(manifest["items"])
    blob = render(manifest)

    out = Path(args.out)
    if args.check:
        if not out.is_file():
            print(f"CHECK FAIL: missing {out}", file=sys.stderr)
            return 1
        if out.read_text(encoding="utf-8") != blob:
            print(f"CHECK FAIL: {out} is not reproducible", file=sys.stderr)
            return 1
        print(f"CHECK OK: corpus reproducible, {manifest['counts']['total']} items, "
              f"sha256={manifest['corpus_sha256']}")
        return 0
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(blob, encoding="utf-8")
    print(f"wrote {out} items={manifest['counts']['total']} sha256={manifest['corpus_sha256']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
