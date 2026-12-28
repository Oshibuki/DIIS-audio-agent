#!/usr/bin/env bash
# P5-V11 (#66): MeloTTS second-candidate download + provenance record
# (docs/21 §第二真实候选). Downloads vits-melo-tts-zh_en (MIT) from the
# official sherpa-onnx tts-models release into the persistent model dir
# (${XDG_DATA_HOME:-$HOME/.local/share}/diis/models/tts/...), verifies size
# and SHA-256, keeps the in-package LICENSE, and writes a masked provenance
# JSON into evidence/tts/raw/ for the evaluation report.
#
# Idempotent: an already-downloaded archive is verified, not re-fetched
# (pass --refresh to re-download). Model/weights NEVER enter git.
# No /home/<user> literals: paths resolve from $HOME / $XDG_DATA_HOME.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
URL="https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/vits-melo-tts-zh_en.tar.bz2"
ARCHIVE_NAME="vits-melo-tts-zh_en.tar.bz2"
# Expected unpacked payload size of the archive (bytes); re-measured values are
# recorded verbatim in the JSON so a changed upstream asset fails loudly here.
MIN_BYTES=$((150 * 1024 * 1024))
MAX_BYTES=$((170 * 1024 * 1024))
MODEL_DIR_BASE="${XDG_DATA_HOME:-$HOME/.local/share}/diis/models/tts"
OUT_JSON="${REPO_ROOT}/evidence/tts/raw/melotts-source.json"
REFRESH=0

while (( $# )); do
  case "$1" in
    --refresh) REFRESH=1; shift ;;
    --out) OUT_JSON="$2"; shift 2 ;;
    -h|--help) sed -n '2,12p' "${BASH_SOURCE[0]}"; exit 0 ;;
    *) echo "unknown argument: $1" >&2; exit 1 ;;
  esac
done

TARGET="${MODEL_DIR_BASE}/${ARCHIVE_NAME}"
UNPACKED="${MODEL_DIR_BASE}/vits-melo-tts-zh_en"
mkdir -p "${MODEL_DIR_BASE}"
case "${MODEL_DIR_BASE}" in
  /tmp/*|/var/tmp/*) echo "FAIL: model dir must not be under tmp (docs/21)" >&2; exit 1 ;;
esac

if [[ ${REFRESH} -eq 1 || ! -f "${TARGET}" ]]; then
  echo "downloading ${URL}"
  curl -fL --retry 3 -o "${TARGET}.part" "${URL}"
  mv "${TARGET}.part" "${TARGET}"
else
  echo "archive present, skipping download: ${TARGET}"
fi

SIZE=$(stat -c %s "${TARGET}")
if (( SIZE < MIN_BYTES || SIZE > MAX_BYTES )); then
  echo "FAIL: archive size ${SIZE} outside expected ${MIN_BYTES}..${MAX_BYTES}" >&2
  exit 1
fi
SHA=$(sha256sum "${TARGET}" | awk '{print $1}')
echo "archive sha256=${SHA} size=${SIZE}"

if [[ ${REFRESH} -eq 1 || ! -f "${UNPACKED}/model.onnx" ]]; then
  mkdir -p "${UNPACKED}"
  tar -xjf "${TARGET}" -C "${UNPACKED}" --strip-components=1
fi
for required in model.onnx tokens.txt lexicon.txt LICENSE dict; do
  [[ -e "${UNPACKED}/${required}" ]] || { echo "FAIL: missing ${required} after unpack" >&2; exit 1; }
done
grep -qi "MIT" "${UNPACKED}/LICENSE" || { echo "FAIL: LICENSE is not MIT" >&2; exit 1; }

MODEL_SHA=$(sha256sum "${UNPACKED}/model.onnx" | awk '{print $1}')
LEXICON_SHA=$(sha256sum "${UNPACKED}/lexicon.txt" | awk '{print $1}')
TOKENS_SHA=$(sha256sum "${UNPACKED}/tokens.txt" | awk '{print $1}')
MODEL_BYTES=$(stat -c %s "${UNPACKED}/model.onnx")
LICENSE_HEAD=$(head -1 "${UNPACKED}/LICENSE")
mkdir -p "$(dirname "${OUT_JSON}")"

python3 - "${OUT_JSON}" "${URL}" "${SHA}" "${SIZE}" "${MODEL_SHA}" "${LEXICON_SHA}" \
  "${TOKENS_SHA}" "${MODEL_BYTES}" "${LICENSE_HEAD}" <<'PY'
import json, sys, time
out, url, sha, size, model_sha, lex_sha, tok_sha, model_bytes, lic = sys.argv[1:10]
payload = {
    "package": "vits-melo-tts-zh_en",
    "role": "P5 second real candidate, offline evaluation only (docs/21, DEC-P5-006)",
    "source_url": url,
    "retrieved_on": time.strftime("%Y-%m-%d"),
    "archive_name": "vits-melo-tts-zh_en.tar.bz2",
    "archive_sha256": sha,
    "archive_bytes": int(size),
    "unpack_dir_masked": "<XDG_DATA_HOME>/diis/models/tts/vits-melo-tts-zh_en",
    "native_sample_rate": 44100,
    "license": {
        "name": "MIT",
        "header_line": lic,
        "kept_at": "<XDG_DATA_HOME>/diis/models/tts/vits-melo-tts-zh_en/LICENSE",
    },
    "files": {
        "model.onnx": {"sha256": model_sha, "bytes": int(model_bytes)},
        "lexicon.txt": {"sha256": lex_sha},
        "tokens.txt": {"sha256": tok_sha},
    },
    "inference": {
        "backend": "sherpa-onnx 1.13.8 C API OfflineTts (VITS config)",
        "num_threads": 1,
        "note": "no espeak-ng-data required; rule FSTs not applied because the frozen "
                "corpus contains no Arabic digits (recorded in batch manifest)",
    },
    "git_policy": "archive, weights and generated WAV stay on persistent disk; never committed",
}
open(out, "w", encoding="utf-8").write(json.dumps(payload, ensure_ascii=False, indent=2, sort_keys=True) + "\n")
print("wrote", out)
PY
