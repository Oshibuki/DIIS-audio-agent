#!/usr/bin/env bash
# Issue #72 (P6-V3): source build of libwebrtc-audio-processing (route A, Q1 pre-approved).
#
# - No sudo, no system directories, no /tmp: everything lands under the persistent
#   prefix ${XDG_DATA_HOME:-$HOME/.local/share}/diis/deps/webrtc-audio-processing/
#   (sources/, tools/, build/, install/).
# - Pinned upstream: webrtc-audio-processing v1.3 (git commit 8e258a19...), tarball
#   SHA-256 verified before extraction; meson wrap pins abseil-cpp 20230125.1
#   (source + wrapdb patch SHA-256 verified by meson and re-checked here).
# - Reproducible: pinned meson (1.5.1) in a prefix-local venv, fixed options
#   (-Dbuildtype=release --wrap-mode=default), recorded in BUILD-INFO.json with
#   installed artifact SHA-256 and license texts.
# - Usage: webrtc-audio-processing.sh [--check] [--prefix DIR]
set -euo pipefail

WEBRTC_VERSION="1.3"
WEBRTC_TAG="v1.3"
WEBRTC_COMMIT="8e258a1933d405073c9e6465628a69ac7d2a1f13"
WEBRTC_TARBALL="webrtc-audio-processing-v1.3.tar.gz"
WEBRTC_SOURCE_URL="https://gitlab.freedesktop.org/pulseaudio/webrtc-audio-processing/-/archive/v1.3/webrtc-audio-processing-v1.3.tar.gz"
WEBRTC_SOURCE_SHA256="b04404884e705464c1a2da0d5036ae0fc02d87ed150faa7da4536c99d6966660"
WEBRTC_LICENSE="BSD-3-Clause"
ABSEIL_VERSION="20230125.1"
ABSEIL_SOURCE_URL="https://github.com/abseil/abseil-cpp/archive/20230125.1.tar.gz"
ABSEIL_SOURCE_SHA256="81311c17599b3712069ded20cca09a62ab0bf2a89dfa16993786c8782b7ed145"
ABSEIL_PATCH_URL="https://wrapdb.mesonbuild.com/v2/abseil-cpp_20230125.1-4/get_patch"
ABSEIL_PATCH_SHA256="112ee72052049d930396c2778fc1c6e184137905dd75d60a97dcfc386426610d"
ABSEIL_LICENSE="Apache-2.0"
MESON_VERSION="1.5.1"

CHECK_ONLY=0
if [[ "${DIIS_WEBRTC_AUDIO_PROCESSING_PREFIX:-}" != "" ]]; then
  PREFIX="${DIIS_WEBRTC_AUDIO_PROCESSING_PREFIX}"
else
  PREFIX="${XDG_DATA_HOME:-$HOME/.local/share}/diis/deps/webrtc-audio-processing"
fi

while [[ $# -gt 0 ]]; do
  case "$1" in
    --check) CHECK_ONLY=1; shift ;;
    --prefix)
      [[ $# -ge 2 ]] || { echo "error: --prefix requires a directory" >&2; exit 2; }
      PREFIX="$2"; shift 2 ;;
    -h|--help)
      sed -n '2,16p' "$0"; exit 0 ;;
    *)
      echo "error: unknown argument '$1' (use --check or --prefix DIR)" >&2; exit 2 ;;
  esac
done

# Resolve to a canonical path without requiring it to exist yet.
PREFIX="$(readlink -m "$PREFIX")"
case "$PREFIX" in
  /tmp|/tmp/*|/var/tmp|/var/tmp/*)
    echo "error: prefix '$PREFIX' is under /tmp or /var/tmp; choose a persistent directory" >&2
    exit 1 ;;
esac
if [[ "$PREFIX" == "/" || "$PREFIX" == "$HOME" ]]; then
  echo "error: refusing to use '$PREFIX' as the dependency prefix" >&2
  exit 1
fi

SOURCES_DIR="$PREFIX/sources"
SRC_DIR="$SOURCES_DIR/webrtc-audio-processing-${WEBRTC_TAG}"
TOOLS_DIR="$PREFIX/tools"
MESON_VENV="$TOOLS_DIR/mesonenv"
MESON="$MESON_VENV/bin/meson"
BUILD_DIR="$PREFIX/build"
INSTALL_DIR="$PREFIX/install"
MANIFEST_DIR="$INSTALL_DIR/share/diis/webrtc-audio-processing"
MANIFEST="$MANIFEST_DIR/BUILD-INFO.json"
LICENSE_DIR="$INSTALL_DIR/share/doc/webrtc-audio-processing"

sha256_of() { sha256sum "$1" | awk '{print $1}'; }

verify_sha256() {
  local path="$1" expected="$2" label="$3" actual
  if [[ ! -f "$path" ]]; then
    echo "error: $label missing: $path" >&2
    exit 1
  fi
  actual="$(sha256_of "$path")"
  if [[ "$actual" != "$expected" ]]; then
    echo "error: $label SHA-256 mismatch: expected $expected, got $actual" >&2
    exit 1
  fi
}

check_install() {
  local fail=0
  if [[ ! -f "$MANIFEST" ]]; then
    echo "error: manifest missing: $MANIFEST" >&2
    return 1
  fi
  python3 - "$MANIFEST" "$INSTALL_DIR" "$WEBRTC_VERSION" "$WEBRTC_SOURCE_SHA256" <<'PY' || fail=1
import hashlib, json, os, re, sys
manifest_path, install_dir, version, source_sha = sys.argv[1:5]
try:
    m = json.load(open(manifest_path, encoding="utf-8"))
except Exception as exc:
    print(f"error: manifest is not valid JSON: {exc}", file=sys.stderr)
    sys.exit(1)
def fail(msg):
    print(f"error: {msg}", file=sys.stderr)
    sys.exit(1)
if m.get("component") != "libwebrtc-audio-processing":
    fail("manifest component mismatch")
if m.get("version") != version:
    fail(f"manifest version mismatch: {m.get('version')!r} != {version!r}")
if m.get("source_sha256") != source_sha:
    fail("manifest source_sha256 mismatch")
if m.get("license") != "BSD-3-Clause":
    fail("manifest license must be BSD-3-Clause")
bundled = m.get("bundled") or []
if not any(b.get("component") == "abseil-cpp" and b.get("version") == "20230125.1"
           and b.get("source_sha256") == "81311c17599b3712069ded20cca09a62ab0bf2a89dfa16993786c8782b7ed145"
           and b.get("license") == "Apache-2.0" for b in bundled):
    fail("manifest bundled abseil-cpp registration mismatch")
lib_rel = m.get("library_relpath", "")
lib_path = os.path.join(install_dir, lib_rel)
if not os.path.isfile(lib_path):
    fail(f"installed library missing: {lib_path}")
actual = hashlib.sha256(open(lib_path, "rb").read()).hexdigest()
if actual != m.get("library_sha256"):
    fail(f"installed library sha256 mismatch: {actual} != {m.get('library_sha256')}")
header = os.path.join(install_dir, "include/webrtc-audio-processing-1/modules/audio_processing/include/audio_processing.h")
if not os.path.isfile(header):
    fail(f"installed header missing: {header}")
for rel in m.get("pc_files", []):
    if not os.path.isfile(os.path.join(install_dir, rel)):
        fail(f"pkg-config file missing: {rel}")
for entry in m.get("license_files", []):
    rel, expected_sha = (entry["path"], entry["sha256"]) if isinstance(entry, dict) else (entry, None)
    p = os.path.join(install_dir, rel)
    if not os.path.isfile(p):
        fail(f"license file missing: {p}")
    if expected_sha is not None:
        got = hashlib.sha256(open(p, "rb").read()).hexdigest()
        if got != expected_sha:
            fail(f"license file sha256 mismatch: {rel}")
copying = open(os.path.join(install_dir, "share/doc/webrtc-audio-processing/COPYING"), encoding="utf-8").read()
if not re.search(r"Redistribution and use in source and binary forms", copying) or "Neither the name of Google" not in copying:
    fail("COPYING does not contain the expected BSD-3-Clause terms")
absl_license = open(os.path.join(install_dir, "share/doc/webrtc-audio-processing/abseil-cpp-LICENSE"), encoding="utf-8").read()
if "Apache License" not in absl_license:
    fail("abseil-cpp-LICENSE does not contain the Apache License text")
print(f"OK prefix={install_dir} version={version} library_sha256={actual}")
PY
  [[ $fail -eq 0 ]] || return 1

  local lib_rel
  lib_rel="$(python3 - "$MANIFEST" <<'PY'
import json, sys
print(json.load(open(sys.argv[1], encoding="utf-8"))["library_relpath"])
PY
)"
  local lib_dir
  lib_dir="$(dirname "$INSTALL_DIR/$lib_rel")"
  if ! PKG_CONFIG_PATH="$lib_dir/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}" \
       pkg-config --modversion libwebrtc-audio-processing-1 >/dev/null 2>&1; then
    echo "error: pkg-config cannot resolve libwebrtc-audio-processing-1 from $lib_dir/pkgconfig" >&2
    return 1
  fi
  return 0
}

if [[ $CHECK_ONLY -eq 1 ]]; then
  check_install
  echo "webrtc-audio-processing ${WEBRTC_VERSION} install check passed: ${INSTALL_DIR}"
  exit 0
fi

mkdir -p "$SOURCES_DIR"

# 1. Fetch and verify the pinned source tarball.
TARBALL_PATH="$SOURCES_DIR/$WEBRTC_TARBALL"
if [[ ! -f "$TARBALL_PATH" ]]; then
  echo "downloading ${WEBRTC_SOURCE_URL} -> ${TARBALL_PATH}"
  TMP_PATH="${TARBALL_PATH}.part"
  if command -v curl >/dev/null 2>&1; then
    curl -fL --retry 3 --retry-delay 2 -o "$TMP_PATH" "$WEBRTC_SOURCE_URL"
  elif command -v wget >/dev/null 2>&1; then
    wget -O "$TMP_PATH" "$WEBRTC_SOURCE_URL"
  else
    echo "error: curl or wget is required to download the pinned source tarball" >&2
    exit 1
  fi
  mv "$TMP_PATH" "$TARBALL_PATH"
fi
verify_sha256 "$TARBALL_PATH" "$WEBRTC_SOURCE_SHA256" "webrtc-audio-processing ${WEBRTC_TAG} tarball"

# 2. Extract once (read-only upstream tree; meson only writes build/ and subprojects/).
if [[ ! -f "$SRC_DIR/meson.build" ]]; then
  echo "extracting ${TARBALL_PATH}"
  tar -xzf "$TARBALL_PATH" -C "$SOURCES_DIR"
fi
[[ -f "$SRC_DIR/COPYING" && -f "$SRC_DIR/webrtc/LICENSE" ]] || {
  echo "error: upstream COPYING/webrtc/LICENSE missing in $SRC_DIR" >&2; exit 1;
}
grep -q "Redistribution and use in source and binary forms" "$SRC_DIR/COPYING" || {
  echo "error: upstream COPYING is not the expected BSD-3-Clause text" >&2; exit 1;
}

# 3. Prefix-local pinned meson (no system package, no sudo).
if [[ ! -x "$MESON" ]]; then
  echo "creating prefix-local python venv and installing meson ${MESON_VERSION}"
  python3 -m venv "$MESON_VENV"
  "$MESON_VENV/bin/pip" install --quiet --disable-pip-version-check \
    "meson==${MESON_VERSION}"
fi
[[ "$("$MESON" --version)" == "$MESON_VERSION" ]] || {
  echo "error: expected meson ${MESON_VERSION}, got $("$MESON" --version)" >&2; exit 1;
}

# 4. Configure/build/install into the persistent prefix.
if [[ -d "$BUILD_DIR/meson-private" ]]; then
  "$MESON" setup --reconfigure "$BUILD_DIR" "$SRC_DIR" \
    -Dprefix="$INSTALL_DIR" -Dbuildtype=release --wrap-mode=default
else
  mkdir -p "$BUILD_DIR"
  "$MESON" setup "$BUILD_DIR" "$SRC_DIR" \
    -Dprefix="$INSTALL_DIR" -Dbuildtype=release --wrap-mode=default
fi
ninja -C "$BUILD_DIR" -j "${DIIS_AEC_BUILD_JOBS:-4}"
ninja -C "$BUILD_DIR" install

# 5. Verify the meson wrap cache hashes (meson already enforces wrap hashes).
verify_sha256 "$SRC_DIR/subprojects/packagecache/abseil-cpp-${ABSEIL_VERSION}.tar.gz" \
  "$ABSEIL_SOURCE_SHA256" "abseil-cpp ${ABSEIL_VERSION} tarball"
verify_sha256 "$SRC_DIR/subprojects/packagecache/abseil-cpp_20230125.1-4_patch.zip" \
  "$ABSEIL_PATCH_SHA256" "abseil-cpp wrap patch"

# 6. Locate the installed libdir and publish the Debian-style pkg-config alias
#    (`libwebrtc-audio-processing-1`, the name docs/22 §AECProvider route A uses)
#    plus licenses and the install manifest.
UPSTREAM_PC="$(find "$INSTALL_DIR" -path '*/pkgconfig/webrtc-audio-processing-1.pc' -print -quit)"
[[ -n "$UPSTREAM_PC" ]] || { echo "error: upstream pkg-config file was not installed" >&2; exit 1; }
PC_DIR="$(dirname "$UPSTREAM_PC")"
LIB_DIR="$(dirname "$PC_DIR")"
LIB_REL="${LIB_DIR#"$INSTALL_DIR"/}"
PC_REL="${PC_DIR#"$INSTALL_DIR"/}"
LIB_FILE="$LIB_DIR/libwebrtc-audio-processing-1.so.3"
[[ -f "$LIB_FILE" ]] || { echo "error: installed library missing: $LIB_FILE" >&2; exit 1; }

ALIAS_PC="$PC_DIR/libwebrtc-audio-processing-1.pc"
cat > "$ALIAS_PC" <<EOF
prefix=${INSTALL_DIR}
includedir=\${prefix}/include
libdir=\${prefix}/${LIB_REL}

Name: libwebrtc-audio-processing-1
Description: WebRTC Audio Processing library (DIIS source build, pinned ${WEBRTC_TAG})
Version: ${WEBRTC_VERSION}
Libs: -L\${libdir} -lwebrtc-audio-processing-1
Libs.private: -lrt -pthread
Cflags: -I\${includedir}/webrtc-audio-processing-1 -I\${includedir} -DWEBRTC_LIBRARY_IMPL -DWEBRTC_POSIX
EOF

mkdir -p "$LICENSE_DIR" "$MANIFEST_DIR"
cp "$SRC_DIR/COPYING" "$LICENSE_DIR/COPYING"
cp "$SRC_DIR/webrtc/LICENSE" "$LICENSE_DIR/webrtc-LICENSE"
cp "$SRC_DIR/subprojects/abseil-cpp-${ABSEIL_VERSION}/LICENSE" "$LICENSE_DIR/abseil-cpp-LICENSE"

LIB_SHA256="$(sha256_of "$LIB_FILE")"
COPYING_SHA256="$(sha256_of "$LICENSE_DIR/COPYING")"
WEBRTC_LICENSE_SHA256="$(sha256_of "$LICENSE_DIR/webrtc-LICENSE")"
ABSEIL_LICENSE_SHA256="$(sha256_of "$LICENSE_DIR/abseil-cpp-LICENSE")"

python3 - "$MANIFEST" <<PY
import json, sys
manifest = {
    "component": "libwebrtc-audio-processing",
    "version": "${WEBRTC_VERSION}",
    "git_tag": "${WEBRTC_TAG}",
    "git_commit": "${WEBRTC_COMMIT}",
    "source_url": "${WEBRTC_SOURCE_URL}",
    "source_sha256": "${WEBRTC_SOURCE_SHA256}",
    "license": "${WEBRTC_LICENSE}",
    "license_files": [
        {"path": "share/doc/webrtc-audio-processing/COPYING", "sha256": "${COPYING_SHA256}"},
        {"path": "share/doc/webrtc-audio-processing/webrtc-LICENSE", "sha256": "${WEBRTC_LICENSE_SHA256}"},
        {"path": "share/doc/webrtc-audio-processing/abseil-cpp-LICENSE", "sha256": "${ABSEIL_LICENSE_SHA256}"},
    ],
    "bundled": [
        {
            "component": "abseil-cpp",
            "version": "${ABSEIL_VERSION}",
            "source_url": "${ABSEIL_SOURCE_URL}",
            "source_sha256": "${ABSEIL_SOURCE_SHA256}",
            "patch_url": "${ABSEIL_PATCH_URL}",
            "patch_sha256": "${ABSEIL_PATCH_SHA256}",
            "license": "${ABSEIL_LICENSE}",
        }
    ],
    "lib_dir": "${LIB_REL}",
    "library_relpath": "${LIB_REL}/libwebrtc-audio-processing-1.so.3",
    "library_sha256": "${LIB_SHA256}",
    "pc_files": [
        "${PC_REL}/webrtc-audio-processing-1.pc",
        "${PC_REL}/libwebrtc-audio-processing-1.pc",
    ],
    "build": {
        "buildtype": "release",
        "meson_version": "${MESON_VERSION}",
        "wrap_mode": "default",
        "compiler": "host",
    },
}
with open(sys.argv[1], "w", encoding="utf-8") as fh:
    json.dump(manifest, fh, indent=2, sort_keys=True)
    fh.write("\n")
PY

check_install
echo "webrtc-audio-processing ${WEBRTC_VERSION} built and installed:"
echo "  prefix: ${INSTALL_DIR}"
echo "  library_sha256: ${LIB_SHA256}"
echo "  manifest: ${MANIFEST}"
echo "  use: -DDIIS_BUILD_AEC=ON -DDIIS_WEBRTC_AUDIO_PROCESSING_PREFIX=${INSTALL_DIR}"
