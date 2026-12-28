#!/usr/bin/env python3
"""P6-V9 (#78) zh-barge corpus recording script (docs/23 §zh-barge 语料规范).

Real mode records the 40-item checklist on the target machine under the
physical HDA external playback condition (playback sink logged, capture source
= target HDA input) into persistent disk:
  ${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge/
Files follow <subset>-<NN>-<take>.wav; the take manifest (id/subset/category/
text-or-cue/duration_ms/sha256/capture metadata) is written next to them as
takes.json. Audio is never committed to git.

--smoke writes deterministic synthetic placeholder WAVs (16 kHz mono) plus
takes-smoke.json under <root>/smoke/ without touching any audio device. The
take manifest is marked manifest_kind=smoke-synthetic and cannot be cited as
recorded evidence (zh-barge-verify.py rejects it without --allow-synthetic).

Both modes resume: existing valid takes (sha256 + WAV header checked) are
skipped; missing or corrupt takes are recorded again. The manifest is rewritten
atomically after every take.

Real recording requires an approved P6.5 recording window (Q2) and the target
machine conditions; the script performs a preflight (pactl default sink check
+ capture source presence) and refuses /tmp roots.
"""
import argparse
import json
import os
import select
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from datetime import datetime
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import zh_barge_lib as lib  # noqa: E402

SUBSET_MAX_MS = {"barge-true": 8000, "barge-nonvoice": 6000, "barge-bg": 20000}
SMOKE_RATE = 16000
SESSION_FIELDS = ("operator", "room", "microphone", "placement", "batch_id")


def now_iso():
    return datetime.now().astimezone().isoformat(timespec="seconds")


def now_date():
    return datetime.now().astimezone().strftime("%Y-%m-%d")


def write_json_atomic(path, data):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    text = json.dumps(data, ensure_ascii=False, indent=2, sort_keys=True) + "\n"
    fd, tmp_name = tempfile.mkstemp(prefix=f".{path.name}.", suffix=".tmp", dir=str(path.parent))
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as handle:
            handle.write(text)
        os.replace(tmp_name, path)
    finally:
        if os.path.exists(tmp_name):
            os.unlink(tmp_name)


def root_is_temp(root):
    resolved = Path(root).expanduser().resolve()
    temps = {Path("/tmp"), Path("/var/tmp"), Path(tempfile.gettempdir())}
    return any(resolved == temp or temp in resolved.parents for temp in temps)


def preflight_device(sink, source):
    for tool in ("pactl", "pw-record"):
        if shutil.which(tool) is None:
            raise RuntimeError(f"required tool missing: {tool}")
    sources = subprocess.run(
        ["pactl", "list", "short", "sources"], capture_output=True, text=True, check=False
    )
    if sources.returncode != 0 or source not in sources.stdout:
        raise RuntimeError(
            f"capture source {source!r} not present (docs/23 target-machine HDA capture chain)"
        )
    default_sink = subprocess.run(
        ["pactl", "get-default-sink"], capture_output=True, text=True, check=False
    )
    if default_sink.returncode != 0 or default_sink.stdout.strip() != sink:
        raise RuntimeError(
            "physical HDA external playback condition not met: "
            f"default sink={default_sink.stdout.strip()!r}, expected {sink!r}"
        )


def capture_pcm(source, rate, channels, max_ms, raw_path):
    """Record raw s16le PCM with pw-record until Enter (tty) or max_ms."""
    raw_path = Path(raw_path)
    raw_path.unlink(missing_ok=True)
    cmd = [
        "pw-record",
        "--raw",
        "--target",
        source,
        "--rate",
        str(rate),
        "--channels",
        str(channels),
        "--format",
        "s16",
        str(raw_path),
    ]
    interactive = sys.stdin.isatty()
    proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    stderr = ""
    try:
        deadline = time.monotonic() + max_ms / 1000.0
        while proc.poll() is None:
            if time.monotonic() >= deadline:
                break
            if interactive:
                ready, _, _ = select.select([sys.stdin], [], [], 0.1)
                if ready:
                    sys.stdin.readline()
                    break
            else:
                time.sleep(0.05)
        if proc.poll() is None:
            proc.send_signal(signal.SIGINT)
            try:
                proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
        stderr = proc.stderr.read() if proc.stderr is not None else ""
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()
        if proc.returncode not in (0, None):
            stderr = (stderr + f" (pw-record rc={proc.returncode})").strip()
    data = raw_path.read_bytes() if raw_path.is_file() else b""
    raw_path.unlink(missing_ok=True)
    frame = 2 * channels
    return data[: len(data) // frame * frame], stderr.strip(), proc.returncode


def resolve_session(args):
    data = {}
    if args.session is not None:
        loaded = lib.load_json(args.session)
        if not isinstance(loaded, dict):
            raise RuntimeError("--session file must be a JSON object")
        data.update(loaded)
    for field in SESSION_FIELDS:
        value = getattr(args, field)
        if value:
            data[field] = value
    if args.notes:
        data["notes"] = args.notes
    data["recorded_on"] = args.recorded_on or data.get("recorded_on") or now_iso()
    data["playback_sink"] = args.sink
    data["capture_source"] = args.source
    missing = [field for field in SESSION_FIELDS if not str(data.get(field, "")).strip()]
    if missing:
        raise RuntimeError(
            "missing capture session fields: " + ", ".join(missing)
            + " (pass --session <json> or --operator/--room/--microphone/--placement/--batch-id)"
        )
    return data


def select_items(checklist, args):
    items = checklist["items"]
    if args.only:
        wanted = set(args.only)
        known = {item["id"] for item in items}
        unknown = sorted(wanted - known)
        if unknown:
            raise RuntimeError(f"unknown item ids: {unknown}")
        items = [item for item in items if item["id"] in wanted]
    if args.subset:
        wanted_subsets = set(args.subset)
        items = [item for item in items if item["subset"] in wanted_subsets]
    return items


def build_session(session, takes, kind):
    if kind == "smoke-synthetic":
        base = {
            "recorded_on": session.get("recorded_on") or now_iso(),
            "operator": "zh-barge-record.py --smoke",
            "room": "synthetic-smoke",
            "microphone": "none (synthetic placeholder)",
            "placement": "none (synthetic placeholder)",
            "playback_sink": "none (synthetic smoke placeholder, no physical device)",
            "capture_source": "none (synthetic smoke placeholder, no physical device)",
            "batch_id": "smoke-synthetic",
            "notes": "synthetic placeholder WAVs; not recorded corpus evidence",
        }
    else:
        base = {
            "recorded_on": session["recorded_on"],
            "operator": session["operator"],
            "room": session["room"],
            "microphone": session["microphone"],
            "placement": session["placement"],
            "playback_sink": session["playback_sink"],
            "capture_source": session["capture_source"],
            "batch_id": session["batch_id"],
        }
        if session.get("notes"):
            base["notes"] = session["notes"]
    distances = sorted({
        float(take["capture"]["distance_m"])
        for take in takes
        if isinstance(take.get("capture"), dict)
        and isinstance(take["capture"].get("distance_m"), (int, float))
    })
    volumes = sorted({
        take["capture"]["volume"]
        for take in takes
        if isinstance(take.get("capture"), dict) and take["capture"].get("volume")
    })
    base["distances_m"] = distances
    base["volume_levels"] = volumes or ["n/a"]
    return base


def build_manifest(checklist, takes, kind, session):
    per_subset = {
        subset: sum(1 for take in takes if take.get("subset") == subset)
        for subset in lib.SUBSETS
    }
    return {
        "$schema_ref": lib.SCHEMA_REF_TAKES,
        "version": 1,
        "generated_on": now_date(),
        "spec_ref": lib.SPEC_REF,
        "manifest_kind": kind,
        "corpus_sha256": checklist["corpus_sha256"],
        "capture_session": build_session(session, takes, kind),
        "takes": takes,
        "summary": {
            "total": len(takes),
            "per_subset": per_subset,
            "synthetic": kind == "smoke-synthetic",
        },
    }


def existing_take_ok(root, record):
    if not isinstance(record, dict):
        return False
    file_name = record.get("file")
    if not isinstance(file_name, str) or "/" in file_name or "\\" in file_name:
        return False
    path = Path(root) / file_name
    if not path.is_file():
        return False
    try:
        info = lib.wav_info(path)
    except Exception:  # noqa: BLE001
        return False
    return (
        info["duration_ms"] == record.get("duration_ms")
        and info["bytes"] == record.get("bytes")
        and info["sample_rate"] == record.get("sample_rate")
        and info["channels"] == record.get("channels")
        and lib.sha256_file(path) == record.get("sha256")
    )


def load_existing_manifest(takes_path, kind):
    if not takes_path.is_file():
        return []
    try:
        manifest = lib.load_json(takes_path)
    except Exception as exc:  # noqa: BLE001
        raise RuntimeError(f"existing take manifest unreadable: {takes_path}: {exc}") from exc
    if manifest.get("manifest_kind") != kind:
        raise RuntimeError(
            f"existing take manifest kind {manifest.get('manifest_kind')!r} != expected {kind!r}"
        )
    takes = manifest.get("takes")
    if not isinstance(takes, list):
        raise RuntimeError(f"existing take manifest has no takes list: {takes_path}")
    return takes


def run(args):
    checklist = lib.load_json(lib.CHECKLIST_PATH)
    items = select_items(checklist, args)
    if not items:
        raise RuntimeError("no checklist items selected")

    smoke = args.smoke
    kind = "smoke-synthetic" if smoke else "recorded"
    take = args.take or ("smoke01" if smoke else "take01")
    if not lib.TAKE_RE.match(take):
        raise RuntimeError(f"invalid --take {take!r}; use [a-z0-9][a-z0-9_-]{{0,31}}")

    if smoke:
        root = (args.root or (lib.default_root() / "smoke")).expanduser()
        takes_path = args.takes or (root / "takes-smoke.json")
        session = {}
        distance = 0.0
        volume = "n/a"
        captured_session = {"recorded_on": now_iso()}
    else:
        root = (args.root or lib.default_root()).expanduser()
        if root_is_temp(root):
            print(
                "error: persistent corpus root must not be under /tmp (docs/23); "
                f"resolved={root.resolve()}",
                file=sys.stderr,
            )
            return 2
        session = resolve_session(args)
        if args.distance is None:
            raise RuntimeError("--distance <meters> is required to log recording placement (docs/23)")
        distance = float(args.distance)
        volume = args.volume or ("medium" if any(it["subset"] == "barge-true" for it in items) else "n/a")
        if any(it["subset"] == "barge-true" for it in items) and volume not in ("low", "medium", "high"):
            raise RuntimeError("barge-true recordings require --volume low|medium|high")
        preflight_device(session["playback_sink"], session["capture_source"])
        root.mkdir(parents=True, exist_ok=True)
        takes_path = args.takes or (root / "takes.json")
        captured_session = session

    records = {}
    for record in load_existing_manifest(takes_path, kind):
        if isinstance(record, dict) and record.get("id") and record.get("take"):
            records[(record["id"], record["take"])] = record

    item_order = {item["id"]: index for index, item in enumerate(checklist["items"])}
    recorded = 0
    skipped = 0
    for index, item in enumerate(items, 1):
        key = (item["id"], take)
        old = records.get(key)
        if old is not None and existing_take_ok(root, old):
            skipped += 1
            print(f"[{index}/{len(items)}] {item['id']} take={take} skip (resume)")
            continue

        target = root / lib.take_filename(item, take)
        if smoke:
            pcm = lib.synthetic_pcm(item, SMOKE_RATE, 1)
            lib.write_wav_atomic(target, pcm, SMOKE_RATE, 1)
            capture = {
                "recorded_on": captured_session["recorded_on"],
                "operator": "zh-barge-record.py --smoke",
                "room": "synthetic-smoke",
                "microphone": "none (synthetic placeholder)",
                "placement": "none (synthetic placeholder)",
                "distance_m": 0.0,
                "volume": "n/a",
            }
        else:
            prompt = item["text"] if item["subset"] == "barge-true" else item["cue"]
            verb = "朗读" if item["subset"] == "barge-true" else "制造"
            print(f"[{index}/{len(items)}] {item['id']} ({item['category']}) 请{verb}：{prompt}")
            max_ms = args.duration_ms or SUBSET_MAX_MS[item["subset"]]
            if sys.stdin.isatty() and args.duration_ms is None:
                input("准备好后按 Enter 开始录音…")
                print(f"录音中（最长 {max_ms} ms），完成按 Enter 结束…")
            raw_path = root / f".{item['id']}-{take}-{os.getpid()}.raw"
            pcm, stderr, rc = capture_pcm(
                session["capture_source"], args.rate, args.channels, max_ms, raw_path
            )
            if not pcm or not any(pcm):
                raise RuntimeError(
                    f"{item['id']}: captured silence/empty audio (pw-record rc={rc}) {stderr}".strip()
                )
            duration_ms = len(pcm) // (2 * args.channels) * 1000.0 / args.rate
            if duration_ms < 100:
                raise RuntimeError(f"{item['id']}: captured too short ({duration_ms:.0f} ms)")
            lib.write_wav_atomic(target, pcm, args.rate, args.channels)
            capture = {
                "recorded_on": session["recorded_on"],
                "operator": session["operator"],
                "room": session["room"],
                "microphone": session["microphone"],
                "placement": session["placement"],
                "distance_m": distance,
                "volume": volume,
            }

        info = lib.wav_info(target)
        sha = lib.sha256_file(target)
        records[key] = {
            "id": item["id"],
            "subset": item["subset"],
            "category": item["category"],
            "text": item["text"],
            "cue": item["cue"],
            "take": take,
            "file": target.name,
            "duration_ms": info["duration_ms"],
            "sha256": sha,
            "bytes": info["bytes"],
            "sample_rate": info["sample_rate"],
            "channels": info["channels"],
            "format": "s16le",
            "synthetic": smoke,
            "capture": capture,
        }
        recorded += 1
        print(f"  wrote {target.name} duration_ms={info['duration_ms']} sha256={sha[:12]}")

    all_takes = sorted(
        records.values(),
        key=lambda record: (item_order.get(record.get("id"), 999), record.get("take", "")),
    )
    if recorded:
        manifest = build_manifest(checklist, all_takes, kind, captured_session)
        write_json_atomic(takes_path, manifest)
    else:
        manifest = lib.load_json(takes_path) if takes_path.is_file() else None

    print(
        f"summary kind={kind} recorded={recorded} skipped={skipped} "
        f"takes_total={len(all_takes)} manifest={takes_path}"
    )
    covered = {record.get("id") for record in all_takes}
    if manifest is not None and covered >= {item["id"] for item in checklist["items"]}:
        failures = [
            (name, detail)
            for name, ok, detail in lib.check_takes(manifest, checklist, root, allow_synthetic=smoke)
            if not ok
        ]
        if failures:
            for name, detail in failures:
                print(f"FAIL {name} {detail}".rstrip(), file=sys.stderr)
            return 1
        print("PASS takes-verify (40/40 checklist items covered)")
    else:
        pending = sorted({item["id"] for item in checklist["items"]} - covered)
        print(f"partial run: pending={len(pending)} ids={pending[:6]}")
    return 0


def show_status(args):
    if args.takes is not None:
        takes_path = args.takes
    elif args.smoke:
        root = (args.root or (lib.default_root() / "smoke")).expanduser()
        takes_path = root / "takes-smoke.json"
    else:
        root = (args.root or lib.default_root()).expanduser()
        takes_path = root / "takes.json"
    checklist = lib.load_json(lib.CHECKLIST_PATH)
    if not takes_path.is_file():
        print(f"no take manifest at {takes_path}")
        print(f"checklist total={len(checklist['items'])} pending=40")
        return 0
    manifest = lib.load_json(takes_path)
    takes = manifest.get("takes", []) if isinstance(manifest, dict) else []
    covered = {take.get("id") for take in takes if isinstance(take, dict)}
    per_subset = {
        subset: sum(1 for item in checklist["items"] if item["id"] in covered and item["subset"] == subset)
        for subset in lib.SUBSETS
    }
    pending = [item["id"] for item in checklist["items"] if item["id"] not in covered]
    print(f"manifest={takes_path} kind={manifest.get('manifest_kind')} takes={len(takes)}")
    print(f"covered={len(covered)}/40 per_subset={per_subset} pending={len(pending)}")
    if pending:
        print("pending ids: " + ", ".join(pending))
    return 0


def build_parser():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--smoke", action="store_true", help="synthetic placeholders, no audio device")
    parser.add_argument("--status", action="store_true", help="show resumable progress and exit")
    parser.add_argument("--root", type=Path, default=None, help="persistent corpus root")
    parser.add_argument("--takes", type=Path, default=None, help="take manifest path")
    parser.add_argument("--take", default=None, help="take name in filename <subset>-<NN>-<take>.wav")
    parser.add_argument("--subset", action="append", choices=lib.SUBSETS, default=None)
    parser.add_argument("--only", action="append", default=None, help="limit to checklist item id")
    parser.add_argument("--session", type=Path, default=None, help="JSON file with capture session fields")
    parser.add_argument("--operator", default=None)
    parser.add_argument("--room", default=None)
    parser.add_argument("--microphone", default=None)
    parser.add_argument("--placement", default=None)
    parser.add_argument("--batch-id", dest="batch_id", default=None)
    parser.add_argument("--recorded-on", dest="recorded_on", default=None)
    parser.add_argument("--notes", default=None)
    parser.add_argument("--sink", default=lib.PLAYBACK_SINK)
    parser.add_argument("--source", default=lib.CAPTURE_SOURCE)
    parser.add_argument("--rate", type=int, default=48000)
    parser.add_argument("--channels", type=int, choices=(1, 2), default=2)
    parser.add_argument("--distance", type=float, default=None, help="recording distance in meters")
    parser.add_argument("--volume", choices=lib.VOLUME_LEVELS, default=None)
    parser.add_argument("--duration-ms", dest="duration_ms", type=int, default=None,
                        help="fixed duration (skip Enter stop)")
    return parser


def main(argv=None):
    parser = build_parser()
    args = parser.parse_args(argv)
    if args.session is not None and args.notes is None:
        try:
            loaded = lib.load_json(args.session)
            if isinstance(loaded, dict) and loaded.get("notes"):
                args.notes = loaded["notes"]
        except Exception:  # noqa: BLE001 - resolve_session reports load failure
            pass
    try:
        if args.status:
            return show_status(args)
        return run(args)
    except RuntimeError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
