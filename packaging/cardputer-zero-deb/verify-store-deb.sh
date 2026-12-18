#!/usr/bin/env bash
set -euo pipefail

usage() {
  echo "Usage: $0 EXACT_ARM64_DEB" >&2
  exit 2
}
[[ $# == 1 ]] || usage

DEB="$(realpath "$1")"
[[ -f "$DEB" ]] || { echo "error: package not found: $DEB" >&2; exit 1; }
ROOT="$(cd -- "$(dirname -- "$0")/../.." && pwd)"
STRIP_CHECK="$ROOT/packaging/cardputer-zero-deb/strip-arm64.sh"
command -v dpkg-deb >/dev/null 2>&1 || { echo "error: dpkg-deb is required" >&2; exit 1; }
command -v sha256sum >/dev/null 2>&1 || { echo "error: sha256sum is required" >&2; exit 1; }

PACKAGE="$(dpkg-deb -f "$DEB" Package)"
ARCH="$(dpkg-deb -f "$DEB" Architecture)"
VERSION="$(dpkg-deb -f "$DEB" Version)"
[[ "$PACKAGE" == meshcore-companion ]] || { echo "error: unexpected package name: $PACKAGE" >&2; exit 1; }
[[ "$ARCH" == arm64 ]] || { echo "error: package architecture is $ARCH, expected arm64" >&2; exit 1; }

WORK="$(mktemp -d "${TMPDIR:-/tmp}/meshcore-store-deb.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
dpkg-deb --extract "$DEB" "$WORK/root"
MANIFEST="$WORK/root/usr/share/doc/meshcore-companion/RELEASE-MANIFEST.txt"
[[ -f "$MANIFEST" ]] || { echo "error: package is missing RELEASE-MANIFEST.txt" >&2; exit 1; }
MANIFEST_VERSION="$(sed -n 's/^Debian version: //p' "$MANIFEST")"
[[ -n "$MANIFEST_VERSION" && "$VERSION" == "$MANIFEST_VERSION" ]] || {
  echo "error: Debian version $VERSION does not match manifest version ${MANIFEST_VERSION:-<missing>}" >&2
  exit 1
}
MANIFEST_ARCH="$(sed -n 's/^Architecture: //p' "$MANIFEST")"
[[ "$MANIFEST_ARCH" == aarch64 ]] || {
  echo "error: manifest architecture is ${MANIFEST_ARCH:-<missing>}, expected aarch64" >&2
  exit 1
}

COMPANION="$WORK/root/usr/lib/meshcore-companion/companion"
GUI="$WORK/root/usr/share/APPLaunch/bin/meshcore-companion-gui"
[[ -f "$COMPANION" && -f "$GUI" ]] || { echo "error: package is missing its Companion or GUI binary" >&2; exit 1; }
"$STRIP_CHECK" --check "$COMPANION" "$GUI"

check_manifest_hash() {
  local binary="$1" field="$2" expected actual
  expected="$(sed -n "s/^${field}: //p" "$MANIFEST")"
  actual="$(sha256sum "$binary" | cut -d' ' -f1)"
  [[ "$expected" =~ ^[[:xdigit:]]{64}$ && "$actual" == "$expected" ]] || {
    echo "error: packaged $(basename "$binary") SHA-256 does not match manifest ($field)" >&2
    exit 1
  }
}
check_manifest_hash "$COMPANION" 'Companion SHA-256'
check_manifest_hash "$GUI" 'GUI SHA-256'

printf 'Package: %s\nVersion: %s\nArchitecture: %s\n' "$PACKAGE" "$VERSION" "$ARCH"
printf 'Selected .deb: %s\nCompressed size: %s bytes\nSHA-256: %s\n' \
  "$DEB" "$(stat -c '%s' "$DEB")" "$(sha256sum "$DEB" | cut -d' ' -f1)"
printf 'Companion: %s bytes; SHA-256 %s\n' \
  "$(stat -c '%s' "$COMPANION")" "$(sha256sum "$COMPANION" | cut -d' ' -f1)"
printf 'GUI: %s bytes; SHA-256 %s\n' \
  "$(stat -c '%s' "$GUI")" "$(sha256sum "$GUI" | cut -d' ' -f1)"
