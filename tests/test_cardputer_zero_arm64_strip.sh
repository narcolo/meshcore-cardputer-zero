#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "$0")/.." && pwd)"
HELPER="$ROOT/packaging/cardputer-zero-deb/strip-arm64.sh"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/meshcore-arm64-strip-test.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT
TOOLS="$TMP/tools"
mkdir -p "$TOOLS"

cat > "$TOOLS/readelf" <<'SH'
#!/usr/bin/env bash
set -euo pipefail
case "$1" in
  -h)
    if grep -q NOT_AARCH64 "$2"; then printf '  Machine: X86-64\n';
    else printf '  Machine: AArch64\n'; fi
    ;;
  -SW)
    if grep -q DEBUGMARK "$2"; then printf '  [ 3] .debug_info PROGBITS\n'; fi
    if grep -q ZDEBUGMARK "$2"; then printf '  [ 4] .zdebug_line PROGBITS\n'; fi
    ;;
  *) exit 2 ;;
esac
SH
cat > "$TOOLS/good-strip" <<'SH'
#!/usr/bin/env bash
set -euo pipefail
[[ "$1" == --strip-unneeded ]] || exit 2
shift
for binary in "$@"; do
  sed -i -e 's/DEBUGMARK/STRIPDONE/g' -e 's/ZDEBUGMARK/ZSTRIPDONE/g' "$binary"
done
SH
cat > "$TOOLS/failing-strip" <<'SH'
#!/usr/bin/env bash
exit 9
SH
cat > "$TOOLS/noop-strip" <<'SH'
#!/usr/bin/env bash
exit 0
SH
chmod 0755 "$TOOLS/readelf" "$TOOLS/good-strip" "$TOOLS/failing-strip" "$TOOLS/noop-strip"

expect_failure() {
  local expected="$1"; shift
  local log="$TMP/failure.log"
  if "$@" >"$log" 2>&1; then
    echo "expected failure containing: $expected" >&2
    exit 1
  fi
  grep -Fq -- "$expected" "$log" || { cat "$log" >&2; exit 1; }
}

BIN="$TMP/fixture"
printf 'AARCH64\nDEBUGMARK\nZDEBUGMARK\n' > "$BIN"
chmod 0755 "$BIN"
PATH="$PATH" READELF="$TOOLS/readelf" AARCH64_STRIP="$TOOLS/good-strip" \
  "$HELPER" "$BIN"
! grep -q DEBUGMARK "$BIN"
! grep -q ZDEBUGMARK "$BIN"

BIN="$TMP/debug-remains"
printf 'AARCH64\nDEBUGMARK\n' > "$BIN"
chmod 0755 "$BIN"
expect_failure 'still contains .debug_* or .zdebug_*' \
  env READELF="$TOOLS/readelf" AARCH64_STRIP="$TOOLS/noop-strip" "$HELPER" "$BIN"

expect_failure '--strip-unneeded failed' \
  env READELF="$TOOLS/readelf" AARCH64_STRIP="$TOOLS/failing-strip" "$HELPER" "$BIN"

expect_failure 'configured AArch64 strip tool is not executable' \
  env READELF="$TOOLS/readelf" AARCH64_STRIP="$TMP/missing-strip" "$HELPER" "$BIN"

expect_failure 'AArch64 strip tool not found' \
  env PATH="$TOOLS" READELF="$TOOLS/readelf" AARCH64_STRIP= \
  /bin/bash "$HELPER" "$BIN"

BIN="$TMP/wrong-architecture"
printf 'NOT_AARCH64\n' > "$BIN"
chmod 0755 "$BIN"
expect_failure 'release binary is not AArch64' \
  env READELF="$TOOLS/readelf" AARCH64_STRIP="$TOOLS/good-strip" "$HELPER" "$BIN"

echo "AArch64 stripping helper success, missing/failing tool, wrong architecture, and residual debug-section checks passed."
