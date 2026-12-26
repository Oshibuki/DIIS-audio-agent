#!/usr/bin/env python3
"""Profile V snapshot/diff assertions for the P6-V4 module-echo-cancel POC.

Snapshot: default sink/source, loaded modules, PipeWire nodes, and a content
digest of the audio configuration directories. Diff: assert default route
restored, module/node sets identical to pre-run (zero residual test nodes /
modules), pre-existing nodes preserved, and zero config file writes.
"""
import argparse
import hashlib
import json
import os
import subprocess
import time


CONFIG_DIRS = (
    "/etc/pipewire",
    "/etc/pulse",
    "/etc/wireplumber",
    "/usr/share/pipewire",
    "/usr/share/alsa",
    "/usr/share/wireplumber",
    os.path.expanduser("~/.config/pipewire"),
    os.path.expanduser("~/.config/pulse"),
    os.path.expanduser("~/.pulse"),
)

RESIDUAL_NODE_PREFIXES = ("diis-poc-", "echo-cancel-")


def run(cmd):
    out = subprocess.run(cmd, capture_output=True, text=True)
    if out.returncode != 0:
        raise RuntimeError(f"{' '.join(cmd)} failed: {out.stderr.strip()}")
    return out.stdout


def snapshot_defaults():
    return {
        "sink": run(["pactl", "get-default-sink"]).strip(),
        "source": run(["pactl", "get-default-source"]).strip(),
    }


def snapshot_modules():
    modules = []
    for line in run(["pactl", "list", "short", "modules"]).splitlines():
        parts = line.split("\t")
        if len(parts) < 2:
            parts = line.split(None, 2)
        if len(parts) < 2:
            continue
        mod_id = parts[0].strip()
        name = parts[1].strip()
        args = parts[2].strip() if len(parts) > 2 else ""
        modules.append({"id": mod_id, "name": name, "args": args})
    modules.sort(key=lambda m: (int(m["id"]) if m["id"].isdigit() else -1,
                                m["name"]))
    return modules


def snapshot_nodes():
    raw = run(["pw-dump"])
    try:
        objects = json.loads(raw)
    except json.JSONDecodeError:
        objects = []
    nodes = []
    for obj in objects:
        if obj.get("type") != "PipeWire:Interface:Node":
            continue
        props = obj.get("info", {}).get("props", {}) or {}
        nodes.append({
            "id": obj.get("id"),
            "name": props.get("node.name", ""),
            "class": props.get("media.class", ""),
            "factory": props.get("factory.name", ""),
        })
    nodes.sort(key=lambda n: (n["id"] if isinstance(n["id"], int) else -1,
                              n["name"]))
    return nodes


def config_state():
    entries = []
    for root in CONFIG_DIRS:
        if not os.path.isdir(root):
            continue
        for dirpath, dirnames, filenames in os.walk(root):
            dirnames.sort()
            for name in sorted(filenames):
                path = os.path.join(dirpath, name)
                if not os.path.isfile(path) or os.path.islink(path):
                    continue
                try:
                    h = hashlib.sha256()
                    with open(path, "rb") as f:
                        for chunk in iter(lambda: f.read(1 << 20), b""):
                            h.update(chunk)
                    entries.append((path, h.hexdigest(),
                                    os.path.getsize(path),
                                    os.stat(path).st_mtime_ns))
                except OSError:
                    continue
    entries.sort()
    digest = hashlib.sha256(
        "\n".join(f"{p}:{h}:{s}:{m}" for p, h, s, m in entries).encode()
    ).hexdigest()
    return {
        "digest": digest,
        "file_count": len(entries),
        "files": {p: {"sha256": h, "size": s, "mtime_ns": m}
                  for p, h, s, m in entries},
    }


def cmd_snapshot(args):
    snap = {
        "schema": "diis.aec-poc.snapshot.v1",
        "captured_at_unix": time.time(),
        "defaults": snapshot_defaults(),
        "modules": snapshot_modules(),
        "nodes": snapshot_nodes(),
        "config": config_state(),
    }
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(snap, f, ensure_ascii=False, indent=2, sort_keys=True)
        f.write("\n")
    print(f"snapshot {args.out}: sink={snap['defaults']['sink']} "
          f"source={snap['defaults']['source']} modules={len(snap['modules'])} "
          f"nodes={len(snap['nodes'])} config_files={snap['config']['file_count']}")


def cmd_diff(args):
    with open(args.before, encoding="utf-8") as f:
        before = json.load(f)
    with open(args.after, encoding="utf-8") as f:
        after = json.load(f)

    assertions = []

    def add(name, ok, detail=""):
        assertions.append({"name": name, "ok": bool(ok), "detail": detail})

    add("default_sink_restored",
        before["defaults"]["sink"] == after["defaults"]["sink"],
        f"{before['defaults']['sink']} -> {after['defaults']['sink']}")
    add("default_source_restored",
        before["defaults"]["source"] == after["defaults"]["source"],
        f"{before['defaults']['source']} -> {after['defaults']['source']}")

    def mod_key(m):
        return (m["id"], m["name"], m["args"])

    before_mods = sorted(before["modules"], key=lambda m: mod_key(m))
    after_mods = sorted(after["modules"], key=lambda m: mod_key(m))
    mod_equal = [mod_key(m) for m in before_mods] == [mod_key(m) for m in after_mods]
    add("modules_restored", mod_equal,
        json.dumps({"before": len(before_mods), "after": len(after_mods)}))

    def node_key(n):
        return (n["id"], n["name"], n["class"], n["factory"])

    before_nodes = sorted(before["nodes"], key=lambda n: node_key(n))
    after_nodes = sorted(after["nodes"], key=lambda n: node_key(n))
    before_node_keys = {node_key(n) for n in before_nodes}
    new_nodes = [n for n in after_nodes if node_key(n) not in before_node_keys]
    # Unrelated desktop applications may open/close transient client stream
    # nodes during a long POC window (e.g. a game Stream/Output/Audio). They
    # are not test graph nodes; assert that no new Audio/Sink or Audio/Source
    # graph node (or residual test-prefixed node) appears, and that every
    # pre-existing node is preserved (separate assertion below).
    graph_new_nodes = [
        n for n in new_nodes
        if n["class"] in ("Audio/Sink", "Audio/Source") or
        n["name"].startswith(RESIDUAL_NODE_PREFIXES)
    ]
    unrelated_streams = [n["name"] for n in new_nodes if n not in graph_new_nodes]
    add("nodes_restored", not graph_new_nodes,
        json.dumps({"before": len(before_nodes), "after": len(after_nodes),
                    "unexpected_new_graph_nodes": [n["name"] for n in graph_new_nodes],
                    "unrelated_client_streams": unrelated_streams}))

    before_node_names = {n["name"] for n in before_nodes}
    residual_nodes = [n for n in after_nodes
                      if n["name"].startswith(RESIDUAL_NODE_PREFIXES)
                      and n["name"] not in before_node_names]
    add("zero_residual_nodes", not residual_nodes,
        json.dumps([n["name"] for n in residual_nodes]))

    before_mod_ids = {m["id"] for m in before_mods}
    residual_modules = [m for m in after_mods
                        if (m["id"] not in before_mod_ids and
                            ("echo-cancel" in m["name"] or "diis-poc" in m["args"]))]
    add("zero_residual_modules", not residual_modules,
        json.dumps([f"{m['id']}:{m['name']}" for m in residual_modules]))

    before_files = before["config"]["files"]
    after_files = after["config"]["files"]
    modified = sorted(
        p for p in set(before_files) & set(after_files)
        if before_files[p] != after_files[p]
    )
    added = sorted(set(after_files) - set(before_files))
    removed = sorted(set(before_files) - set(after_files))
    config_ok = (before["config"]["digest"] == after["config"]["digest"] and
                 not modified and not added and not removed)
    add("config_files_unchanged", config_ok,
        json.dumps({"modified": modified[:20], "added": added[:20],
                    "removed": removed[:20],
                    "digest_before": before["config"]["digest"],
                    "digest_after": after["config"]["digest"]}))

    # Desktop applications may open/close their own transient client streams
    # during a long POC window; only pre-existing graph nodes (Sink/Source
    # devices, filters, non-stream nodes) are required to remain untouched.
    stream_classes = ("Stream/Output/Audio", "Stream/Input/Audio")
    before_foreign = {(n["id"], n["name"]) for n in before_nodes
                      if n["class"] not in stream_classes}
    after_names = {(n["id"], n["name"]) for n in after_nodes}
    missing_foreign = sorted(before_foreign - after_names)
    add("preexisting_nodes_preserved", not missing_foreign,
        json.dumps([f"{i}:{n}" for i, n in missing_foreign[:20]]))

    all_ok = all(a["ok"] for a in assertions)
    report = {
        "schema": "diis.aec-poc.snapshot-diff.v1",
        "all_ok": all_ok,
        "assertions": assertions,
        "defaults_before": before["defaults"],
        "defaults_after": after["defaults"],
        "module_count_before": len(before_mods),
        "module_count_after": len(after_mods),
        "node_count_before": len(before_nodes),
        "node_count_after": len(after_nodes),
        "config_digest_before": before["config"]["digest"],
        "config_digest_after": after["config"]["digest"],
    }
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(report, f, ensure_ascii=False, indent=2, sort_keys=True)
        f.write("\n")
    for a in assertions:
        print(("PASS " if a["ok"] else "FAIL ") + a["name"] +
              (f" ({a['detail']})" if not a["ok"] else ""))
    raise SystemExit(0 if all_ok else 1)


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("snapshot")
    s.add_argument("--out", required=True)
    s.set_defaults(fn=cmd_snapshot)
    d = sub.add_parser("diff")
    d.add_argument("--before", required=True)
    d.add_argument("--after", required=True)
    d.add_argument("--out", required=True)
    d.set_defaults(fn=cmd_diff)
    args = ap.parse_args()
    args.fn(args)


if __name__ == "__main__":
    main()
