#!/usr/bin/env python3
"""P6-V9 (#78) zh-barge corpus validator (docs/23 §zh-barge 语料规范).

Validates:
  * evidence/p6/corpus/zh-barge.json against the committed checklist schema;
  * 40 items / 20-10-10 distribution / subtype coverage / corpus_sha256;
  * recording-environment plan (physical HDA external playback, persistent disk
    root, human read only, audio not committed);
  * an optional take manifest (recorded or --allow-synthetic smoke) and its WAV
    files on persistent disk (existence, WAV header, duration, bytes, sha256);
  * repository audio hygiene (no tracked audio, none under evidence/p6/corpus).

Usage:
  .venv/bin/python scripts/acceptance/zh-barge-verify.py
  .venv/bin/python scripts/acceptance/zh-barge-verify.py --takes <takes.json> \
      --audio-root <persistent-root> [--allow-synthetic]
"""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import zh_barge_lib as lib  # noqa: E402

try:
    import jsonschema
    from jsonschema import Draft202012Validator, FormatChecker
except ImportError:  # pragma: no cover - reported as FAIL below
    jsonschema = None
    Draft202012Validator = None
    FormatChecker = None


def main(argv=None):
    parse = argparse.ArgumentParser(description=__doc__)
    parse.add_argument("--manifest", type=Path, default=lib.CHECKLIST_PATH)
    parse.add_argument("--takes", type=Path, default=None)
    parse.add_argument("--audio-root", type=Path, default=None)
    parse.add_argument("--allow-synthetic", action="store_true")
    parse.add_argument(
        "--simulation", action="store_true",
        help="accept E3 software-simulation manifests (manifest_kind=simulation); "
             "formal recorded/human rules are never relaxed",
    )
    args = parse.parse_args(argv)

    fails = []

    def check(name, ok, detail=""):
        print(f"{'PASS' if ok else 'FAIL'} {name} {detail}".rstrip())
        if not ok:
            fails.append(name)

    if jsonschema is None:
        check("jsonschema-available", False, "jsonschema missing; run with .venv/bin/python")
        print("TOTAL_FAIL", len(fails))
        return 1

    try:
        checklist = lib.load_json(args.manifest)
        checklist_schema = lib.load_json(lib.CHECKLIST_SCHEMA_PATH)
        takes_schema = lib.load_json(lib.TAKES_SCHEMA_PATH)
        Draft202012Validator.check_schema(checklist_schema)
        Draft202012Validator.check_schema(takes_schema)
        check("schema-files-valid", True)
    except Exception as exc:  # noqa: BLE001
        check("manifest-load", False, str(exc)[:200])
        print("TOTAL_FAIL", len(fails))
        return 1

    validator = Draft202012Validator(checklist_schema, format_checker=FormatChecker())
    errors = sorted(validator.iter_errors(checklist), key=lambda e: list(e.path))
    check(
        "checklist-schema",
        not errors,
        "" if not errors else f"{errors[0].message[:160]} at {list(errors[0].path)}",
    )
    check("checklist-spec-ref", checklist.get("spec_ref") == lib.SPEC_REF)
    for name, ok, detail in lib.check_checklist(checklist):
        check(f"checklist-{name}", ok, detail)

    violations = lib.repo_audio_violations()
    check("repo-no-tracked-audio", not violations, "; ".join(violations[:3]))

    if args.takes is not None:
        try:
            takes_manifest = lib.load_json(args.takes)
        except Exception as exc:  # noqa: BLE001
            check("takes-load", False, str(exc)[:200])
            takes_manifest = None
        if takes_manifest is not None:
            validator_takes = Draft202012Validator(takes_schema, format_checker=FormatChecker())
            errors = sorted(validator_takes.iter_errors(takes_manifest), key=lambda e: list(e.path))
            check(
                "takes-schema",
                not errors,
                "" if not errors else f"{errors[0].message[:160]} at {list(errors[0].path)}",
            )
            audio_root = args.audio_root if args.audio_root is not None else lib.default_root()
            for name, ok, detail in lib.check_takes(
                takes_manifest, checklist, audio_root,
                allow_synthetic=args.allow_synthetic,
                allow_simulation=args.simulation,
            ):
                check(name, ok, detail)

    print("TOTAL_FAIL", len(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
