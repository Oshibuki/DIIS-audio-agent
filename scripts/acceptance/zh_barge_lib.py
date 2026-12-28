#!/usr/bin/env python3
"""P6-V9 (#78) zh-barge corpus helpers, checks and synthetic placeholder WAVs.

Shared by scripts/acceptance/zh-barge-verify.py and zh-barge-record.py, and
exercised directly by tests/python/test_zh_barge_corpus.py (stdlib only so the
plain `python3 -m unittest` lane works without jsonschema; schema validation
is layered on top in zh-barge-verify.py inside the .venv lane).
"""
import array
import hashlib
import json
import math
import os
import re
import subprocess
import tempfile
import wave
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CORPUS_DIR = REPO_ROOT / "evidence" / "p6" / "corpus"
CHECKLIST_PATH = CORPUS_DIR / "zh-barge.json"
CHECKLIST_SCHEMA_PATH = CORPUS_DIR / "zh-barge-checklist.schema.json"
TAKES_SCHEMA_PATH = CORPUS_DIR / "zh-barge-takes.schema.json"

SPEC_REF = "docs/23-BARGE-IN-TEST-SPECIFICATION.md#zh-barge-语料规范"
SCHEMA_REF_CHECKLIST = "https://diis.invalid/schemas/0.3/zh-barge/zh-barge-checklist.schema.json"
SCHEMA_REF_TAKES = "https://diis.invalid/schemas/0.3/zh-barge/zh-barge-takes.schema.json"

SUBSETS = ("barge-true", "barge-nonvoice", "barge-bg")
PER_SUBSET = {"barge-true": 20, "barge-nonvoice": 10, "barge-bg": 10}
TOTAL_ITEMS = 40

PLAYBACK_SINK = "alsa_output.pci-0000_03_00.6.analog-stereo"
CAPTURE_SOURCE = "alsa_input.pci-0000_03_00.6.analog-stereo"
SIM_PLAYBACK_SINK = "diis-sim-playback"
SIM_CAPTURE_SOURCE = "diis-sim-mic.monitor"
SIM_GENERATOR_NAME = "scripts/acceptance/zh-barge-sim-gen.ts"
PLAYBACK_CONDITION = "target-machine physical HDA external playback"
PERSISTENT_ROOT_REF = "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge"
FILE_PATTERN = "<subset>-<NN>-<take>.wav"

TRUE_CATEGORIES = ("command", "question", "short_word")
NONVOICE_CATEGORIES = ("cough", "keyboard", "cup_clink", "door")
BG_CATEGORIES = ("background_voice", "tv")
CATEGORIES_BY_SUBSET = {
    "barge-true": TRUE_CATEGORIES,
    "barge-nonvoice": NONVOICE_CATEGORIES,
    "barge-bg": BG_CATEGORIES,
}
PROMPT_FIELD = {"barge-true": "text", "barge-nonvoice": "cue", "barge-bg": "cue"}
VOLUME_LEVELS = ("low", "medium", "high", "n/a")

ID_RE = re.compile(r"^barge-(true|nonvoice|bg)-([0-9]{2})$")
TAKE_RE = re.compile(r"^[a-z0-9][a-z0-9_-]{0,31}$")
FILE_RE = re.compile(r"^barge-(true|nonvoice|bg)-([0-9]{2})-([a-z0-9][a-z0-9_-]{0,31})\.wav$")
SHA_RE = re.compile(r"^[0-9a-f]{64}$")
ARABIC_DIGIT_RE = re.compile(r"[0-9０-９]")
AUDIO_EXTS = (".wav", ".pcm", ".flac", ".ogg", ".mp3", ".m4a")


def default_root():
    """Persistent disk corpus root (docs/23): XDG_DATA_HOME or ~/.local/share."""
    env = os.environ.get("XDG_DATA_HOME")
    base = Path(env) if env else Path.home() / ".local" / "share"
    return base / "diis" / "corpus" / "zh-barge"


def load_json(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 16), b""):
            digest.update(chunk)
    return digest.hexdigest()


def prompt_of(item):
    field = PROMPT_FIELD.get(item.get("subset"))
    return item.get(field) if field else None


def corpus_sha256(items):
    lines = []
    for item in items:
        prompt = prompt_of(item)
        lines.append(f"{item.get('id')}\t{item.get('subset')}\t{prompt}")
    return hashlib.sha256("\n".join(lines).encode("utf-8")).hexdigest()


def cjk_count(text):
    return sum(1 for ch in text if "\u4e00" <= ch <= "\u9fff")


def take_filename(item, take):
    number = item["id"].rsplit("-", 1)[1]
    return f"{item['subset']}-{number}-{take}.wav"


def write_wav_atomic(path, pcm, sample_rate, channels):
    """Wrap raw s16le PCM in a canonical WAV header and atomically install it."""
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    frame_bytes = 2 * channels
    pcm = pcm[: len(pcm) // frame_bytes * frame_bytes]
    if not pcm:
        raise ValueError("empty PCM payload")
    fd, tmp_name = tempfile.mkstemp(prefix=f".{path.name}.", suffix=".tmp", dir=str(path.parent))
    os.close(fd)
    try:
        with wave.open(tmp_name, "wb") as wav:
            wav.setnchannels(channels)
            wav.setsampwidth(2)
            wav.setframerate(sample_rate)
            wav.writeframes(pcm)
        os.replace(tmp_name, path)
    finally:
        if os.path.exists(tmp_name):
            os.unlink(tmp_name)


def wav_info(path):
    path = Path(path)
    with wave.open(str(path), "rb") as wav:
        if wav.getsampwidth() != 2:
            raise ValueError(f"expected 16-bit PCM, got sampwidth={wav.getsampwidth()}")
        channels = wav.getnchannels()
        sample_rate = wav.getframerate()
        frames = wav.getnframes()
    if sample_rate <= 0 or channels <= 0:
        raise ValueError("invalid WAV header")
    return {
        "duration_ms": int(round(frames * 1000 / sample_rate)),
        "bytes": path.stat().st_size,
        "sample_rate": sample_rate,
        "channels": channels,
        "frames": frames,
        "format": "s16le",
    }


def synthetic_pcm(item, sample_rate=16000, channels=1):
    """Deterministic audible placeholder PCM for --smoke (never real E4 audio)."""
    seed = hashlib.sha256(item["id"].encode("utf-8")).digest()
    subset = item.get("subset")
    duration_ms = {"barge-true": 240, "barge-nonvoice": 160, "barge-bg": 320}[subset]
    frames = max(1, sample_rate * duration_ms // 1000)
    samples = array.array("h")
    if subset == "barge-true":
        freq = 300.0 + (seed[0] % 200)
        for i in range(frames):
            samples.append(int(5000 * math.sin(2 * math.pi * freq * i / sample_rate)))
    elif subset == "barge-nonvoice":
        state = int.from_bytes(seed[:4], "little") | 1
        for _ in range(frames):
            state = (1103515245 * state + 12345) & 0x7FFFFFFF
            samples.append((state >> 16) % 6001 - 3000)
    else:
        state = int.from_bytes(seed[:4], "little") | 1
        for i in range(frames):
            state = (1103515245 * state + 12345) & 0x7FFFFFFF
            noise = ((state >> 16) % 4001 - 2000) // 2
            tone = int(3500 * math.sin(2 * math.pi * 180.0 * i / sample_rate))
            samples.append(tone + noise)
    if channels == 2:
        interleaved = array.array("h")
        for value in samples:
            interleaved.append(value)
            interleaved.append(value)
        samples = interleaved
    return samples.tobytes()


def check_checklist(manifest):
    """Semantic checks for the committed 40-item checklist / merged manifest."""
    checks = []

    def add(name, ok, detail=""):
        checks.append((name, bool(ok), detail))

    items = manifest.get("items") if isinstance(manifest, dict) else None
    if not isinstance(items, list):
        items = []
    counts = manifest.get("counts") if isinstance(manifest.get("counts"), dict) else {}
    declared_per = counts.get("per_subset") if isinstance(counts.get("per_subset"), dict) else {}
    actual = {subset: sum(1 for it in items if it.get("subset") == subset) for subset in SUBSETS}
    counts_ok = (
        counts.get("total") == TOTAL_ITEMS
        and declared_per == PER_SUBSET
        and actual == PER_SUBSET
        and len(items) == TOTAL_ITEMS
    )
    add("counts-20-10-10", counts_ok, f"actual={actual}")

    ids = [it.get("id") for it in items]
    id_ok = len(ids) == len(set(ids)) == TOTAL_ITEMS
    for item in items:
        match = ID_RE.match(str(item.get("id", "")))
        if not match:
            id_ok = False
            continue
        if f"barge-{match.group(1)}" != item.get("subset"):
            id_ok = False
    for subset in SUBSETS:
        prefix = subset[len("barge-"):]
        expected = [f"barge-{prefix}-{number:02d}" for number in range(1, PER_SUBSET[subset] + 1)]
        got = [it.get("id") for it in items if it.get("subset") == subset]
        if got != expected:
            id_ok = False
    add("ids-sequential-unique", id_ok, f"n={len(set(ids))}")

    true_items = [it for it in items if it.get("subset") == "barge-true"]
    text_ok = all(
        isinstance(it.get("text"), str)
        and it.get("cue") is None
        and isinstance(it.get("chars_cjk"), int)
        and 2 <= len(it["text"]) <= 20
        and cjk_count(it["text"]) == it["chars_cjk"]
        and 2 <= it["chars_cjk"] <= 20
        for it in true_items
    )
    short_items = [
        it for it in true_items
        if isinstance(it.get("chars_cjk"), int) and 2 <= it["chars_cjk"] <= 6
    ]
    long_items = [
        it for it in true_items
        if isinstance(it.get("chars_cjk"), int) and 7 <= it["chars_cjk"] <= 20
    ]
    true_categories = {it.get("category") for it in true_items}
    add(
        "barge-true-coverage",
        len(true_items) == 20
        and text_ok
        and bool(short_items)
        and bool(long_items)
        and true_categories == set(TRUE_CATEGORIES),
        f"short={len(short_items)} long={len(long_items)} categories={sorted(true_categories)}",
    )

    for subset, allowed in (("barge-nonvoice", NONVOICE_CATEGORIES), ("barge-bg", BG_CATEGORIES)):
        subset_items = [it for it in items if it.get("subset") == subset]
        content_ok = all(
            isinstance(it.get("cue"), str)
            and it.get("text") is None
            and it.get("chars_cjk") is None
            and len(it["cue"]) >= 2
            for it in subset_items
        )
        categories = {it.get("category") for it in subset_items}
        add(
            f"{subset}-coverage",
            len(subset_items) == PER_SUBSET[subset]
            and content_ok
            and categories == set(allowed),
            f"categories={sorted(categories)}",
        )

    prompts_ok = all(
        it.get("category") in CATEGORIES_BY_SUBSET.get(it.get("subset"), ())
        and isinstance(prompt_of(it), str)
        for it in items
    )
    add("items-category-prompt-shape", prompts_ok)
    unique_prompts = {prompt_of(it) for it in items if isinstance(prompt_of(it), str)}
    add("prompts-unique", len(unique_prompts) == TOTAL_ITEMS, f"unique={len(unique_prompts)}")
    no_digits = all(
        not ARABIC_DIGIT_RE.search(prompt_of(it) or "")
        for it in items
    )
    add("prompts-no-arabic-digits", no_digits)
    add("corpus-sha256", corpus_sha256(items) == manifest.get("corpus_sha256"),
        str(manifest.get("corpus_sha256", ""))[:16])

    env = manifest.get("recording_environment") if isinstance(manifest.get("recording_environment"), dict) else {}
    env_ok = (
        env.get("playback_condition") == PLAYBACK_CONDITION
        and env.get("playback_sink") == PLAYBACK_SINK
        and env.get("capture_source") == CAPTURE_SOURCE
        and env.get("same_batch") is True
        and env.get("same_room") is True
        and env.get("same_capture_chain") is True
        and env.get("adjacent_window") is True
        and env.get("human_read_only") is True
        and env.get("tts_synthesis_allowed") is False
        and env.get("persistent_root") == PERSISTENT_ROOT_REF
        and env.get("file_pattern") == FILE_PATTERN
        and isinstance(env.get("recording_window"), str)
        and bool(env.get("recording_window", "").strip())
        and not str(env.get("persistent_root", "")).startswith("/tmp")
    )
    add("recording-environment", env_ok)

    status = manifest.get("status")
    capture_session = env.get("capture_session")
    if status == "checklist":
        actuals_null = all(
            it.get("duration_ms") is None and it.get("sha256") is None and it.get("capture") is None
            for it in items
        )
        add("status-checklist-actuals-null", actuals_null and capture_session is None)
    elif status == "recorded":
        capture_required = (
            "recorded_on", "operator", "room", "microphone", "placement",
            "distance_m", "volume",
        )
        actuals_ok = all(
            isinstance(it.get("duration_ms"), int)
            and it["duration_ms"] >= 1
            and isinstance(it.get("sha256"), str)
            and bool(SHA_RE.match(it["sha256"]))
            and isinstance(it.get("capture"), dict)
            and all(key in it["capture"] for key in capture_required)
            for it in items
        )
        add("status-recorded-actuals", actuals_ok and isinstance(capture_session, dict))
    else:
        add("status-value", False, f"unexpected status={status!r}")
    return checks


def check_takes(manifest, checklist, audio_root, allow_synthetic=False, allow_simulation=False):
    """Semantic + on-disk checks for a recorded, smoke or simulation take manifest.

    Simulation manifests are E3-only; they are rejected unless the caller
    explicitly opts in with allow_simulation=True, and the recorded/human
    rules are never relaxed by that flag.
    """
    checks = []

    def add(name, ok, detail=""):
        checks.append((name, bool(ok), detail))

    kind = manifest.get("manifest_kind")
    is_smoke_synthetic = kind == "smoke-synthetic"
    is_simulation = kind == "simulation"
    is_synthetic = is_smoke_synthetic or is_simulation
    add("takes-kind", kind in ("recorded", "smoke-synthetic", "simulation"), f"kind={kind}")
    add(
        "takes-not-synthetic-as-recorded",
        not (is_smoke_synthetic and not allow_synthetic),
        "synthetic placeholder manifest rejected without --allow-synthetic",
    )
    add(
        "takes-not-simulation-as-recorded",
        not (is_simulation and not allow_simulation),
        "simulation manifest rejected without --simulation (E3 only, never E4)",
    )
    add("takes-corpus-sha256", manifest.get("corpus_sha256") == checklist.get("corpus_sha256"))

    checklist_items = {
        it.get("id"): it for it in checklist.get("items", [])
        if isinstance(it, dict)
    }
    takes = manifest.get("takes") if isinstance(manifest.get("takes"), list) else []
    session = manifest.get("capture_session") if isinstance(manifest.get("capture_session"), dict) else {}
    session_required = (
        "recorded_on", "operator", "room", "microphone", "placement",
        "playback_sink", "capture_source", "distances_m", "volume_levels", "batch_id",
    )
    session_ok = all(
        key in session and session.get(key) not in (None, [], "")
        for key in session_required
    )
    if kind == "recorded":
        session_ok = (
            session_ok
            and session.get("playback_sink") == PLAYBACK_SINK
            and session.get("capture_source") == CAPTURE_SOURCE
        )
    elif kind == "smoke-synthetic":
        session_ok = (
            session_ok
            and "synthetic" in str(session.get("playback_sink", "")).lower()
            and "synthetic" in str(session.get("capture_source", "")).lower()
        )
    elif is_simulation:
        session_ok = (
            session_ok
            and session.get("playback_sink") == SIM_PLAYBACK_SINK
            and session.get("capture_source") == SIM_CAPTURE_SOURCE
        )
    add("takes-capture-session", session_ok, f"sink={session.get('playback_sink')!r}")

    sim = manifest.get("simulation") if isinstance(manifest.get("simulation"), dict) else {}
    sim_ok = (
        is_simulation
        and sim.get("simulation") is True
        and sim.get("evidence_level") == "E3"
        and sim.get("formal_e4") is False
        and isinstance(sim.get("tts_synthesis_allowed"), bool)
        and sim.get("tts_synthesis_allowed") is True
        and sim.get("tts_engine") == "ltvox"
        and isinstance(sim.get("tts_voice_id"), str)
        and bool(sim.get("tts_voice_id"))
        and isinstance(sim.get("tts_style"), int)
        and not isinstance(sim.get("tts_style"), bool)
        and 0 <= sim.get("tts_style") <= 3
        and isinstance(sim.get("tts_sample_rate"), int)
        and isinstance(sim.get("generator"), dict)
        and isinstance(sim["generator"].get("name"), str)
        and bool(sim["generator"]["name"])
        and isinstance(sim["generator"].get("version"), str)
        and bool(sim["generator"]["version"])
        and isinstance(sim.get("seed"), int)
        and not isinstance(sim.get("seed"), bool)
        and isinstance(sim.get("params"), dict)
        and bool(sim.get("params"))
    )
    if is_simulation:
        add("takes-simulation-metadata", sim_ok,
            f"kind={kind} level={sim.get('evidence_level')!r} "
            f"tts_allowed={sim.get('tts_synthesis_allowed')!r} seed={sim.get('seed')!r}")

    covered = set()
    seen_pairs = set()
    seen_files = set()
    record_errors = []
    audio_errors = []
    root = Path(audio_root) if audio_root is not None else None
    capture_required = (
        "recorded_on", "operator", "room", "microphone", "placement",
        "distance_m", "volume",
    )
    used_distances = set()
    used_volumes = set()

    for take in takes:
        item_id = take.get("id")
        item = checklist_items.get(item_id)
        if item is None:
            record_errors.append(f"unknown id {item_id!r}")
            continue
        covered.add(item_id)
        if (
            take.get("subset") != item.get("subset")
            or take.get("category") != item.get("category")
            or prompt_of(take) != prompt_of(item)
        ):
            record_errors.append(f"{item_id}: subset/category/prompt mismatch")
        take_name = take.get("take")
        if not isinstance(take_name, str) or not TAKE_RE.match(take_name):
            record_errors.append(f"{item_id}: bad take {take_name!r}")
            continue
        expected_file = take_filename(item, take_name)
        file_name = take.get("file")
        if not isinstance(file_name, str) or not FILE_RE.match(file_name) or file_name != expected_file:
            record_errors.append(f"{item_id}: bad file {file_name!r} expected {expected_file!r}")
        pair = (item_id, take_name)
        if pair in seen_pairs:
            record_errors.append(f"duplicate take {pair}")
        seen_pairs.add(pair)
        if file_name in seen_files:
            record_errors.append(f"duplicate file {file_name}")
        seen_files.add(file_name)

        capture = take.get("capture") if isinstance(take.get("capture"), dict) else {}
        if not all(key in capture for key in capture_required):
            record_errors.append(f"{item_id}: incomplete capture metadata")
        volume = capture.get("volume")
        distance = capture.get("distance_m")
        if volume not in VOLUME_LEVELS:
            record_errors.append(f"{item_id}: bad volume {volume!r}")
        if distance is not None and (not isinstance(distance, (int, float)) or distance < 0):
            record_errors.append(f"{item_id}: bad distance_m {distance!r}")
        if volume in VOLUME_LEVELS:
            used_volumes.add(volume)
        if isinstance(distance, (int, float)):
            used_distances.add(float(distance))
        if kind == "recorded":
            if take.get("synthetic") is not False:
                record_errors.append(f"{item_id}: recorded take marked synthetic")
            if item.get("subset") == "barge-true":
                if not isinstance(distance, (int, float)):
                    record_errors.append(f"{item_id}: barge-true take missing distance_m")
                if volume not in ("low", "medium", "high"):
                    record_errors.append(f"{item_id}: barge-true take volume must be low/medium/high")
        elif kind == "smoke-synthetic" and take.get("synthetic") is not True:
            record_errors.append(f"{item_id}: smoke take missing synthetic=true")
        elif is_simulation and take.get("synthetic") is not True:
            record_errors.append(f"{item_id}: simulation take missing synthetic=true")

        if root is not None:
            if "/" in str(file_name) or "\\" in str(file_name):
                audio_errors.append(f"{item_id}: file must be a basename, got {file_name!r}")
                continue
            path = root / file_name
            if not path.is_file():
                audio_errors.append(f"{item_id}: missing {path}")
                continue
            try:
                info = wav_info(path)
            except Exception as exc:  # noqa: BLE001 - report any WAV header failure
                audio_errors.append(f"{item_id}: bad WAV {exc}")
                continue
            if info["sample_rate"] != take.get("sample_rate") or info["channels"] != take.get("channels"):
                audio_errors.append(f"{item_id}: format mismatch")
            if info["duration_ms"] != take.get("duration_ms"):
                audio_errors.append(f"{item_id}: duration mismatch {info['duration_ms']} != {take.get('duration_ms')}")
            if info["bytes"] != take.get("bytes"):
                audio_errors.append(f"{item_id}: bytes mismatch")
            if sha256_file(path) != take.get("sha256"):
                audio_errors.append(f"{item_id}: sha256 mismatch")

    missing_items = sorted(set(checklist_items) - covered)
    add("takes-records-shape", not record_errors, "; ".join(record_errors[:4]))
    add("takes-all-40-items-covered", not missing_items and len(covered) == TOTAL_ITEMS,
        f"missing={missing_items[:4]}")
    if root is None:
        add("takes-audio-files", False, "audio_root not provided")
    else:
        add("takes-audio-files", not audio_errors, "; ".join(audio_errors[:4]))

    if session.get("distances_m") is not None:
        session_distances = {float(value) for value in session.get("distances_m", [])}
        session_volumes = set(session.get("volume_levels", []))
        add("takes-session-covers-captures",
            used_distances <= session_distances and used_volumes <= session_volumes,
            f"distances={sorted(used_distances)} volumes={sorted(used_volumes)}")

    summary = manifest.get("summary") if isinstance(manifest.get("summary"), dict) else {}
    actual_per = {subset: sum(1 for take in takes if take.get("subset") == subset) for subset in SUBSETS}
    summary_ok = (
        summary.get("total") == len(takes)
        and summary.get("per_subset") == actual_per
        and summary.get("synthetic") is is_synthetic
    )
    add("takes-summary", summary_ok, f"actual={actual_per}")
    return checks


def repo_audio_violations(repo_root=None):
    """Assertions for 'git does not track audio': tracked files, corpus dir, .gitignore."""
    root = Path(repo_root) if repo_root else REPO_ROOT
    violations = []
    proc = subprocess.run(
        ["git", "-C", str(root), "ls-files", "-z"],
        capture_output=True, text=True, check=False,
    )
    if proc.returncode == 0:
        tracked = [name for name in proc.stdout.split("\0") if name]
        audio = [name for name in tracked if name.lower().endswith(AUDIO_EXTS)]
        if audio:
            violations.append(f"tracked audio: {audio[:4]}")
    else:
        violations.append("git ls-files failed")
    corpus_dir = root / "evidence" / "p6" / "corpus"
    if corpus_dir.is_dir():
        on_disk = [
            str(path.relative_to(root))
            for path in corpus_dir.rglob("*")
            if path.is_file() and path.name.lower().endswith(AUDIO_EXTS)
        ]
        if on_disk:
            violations.append(f"audio under evidence/p6/corpus: {on_disk[:4]}")
    ignore_path = root / ".gitignore"
    ignore_text = ignore_path.read_text(encoding="utf-8") if ignore_path.is_file() else ""
    ignore_lines = {line.strip() for line in ignore_text.splitlines()}
    for pattern in ("*.wav", "*.pcm"):
        if pattern not in ignore_lines:
            violations.append(f".gitignore missing {pattern}")
    return violations
