#!/usr/bin/env bash
set -euo pipefail

usage() {
  echo "Usage: $0 [--check] AARCH64_BINARY..." >&2
  exit 2
}

MODE=strip
if [[ "${1:-}" == --check ]]; then
  MODE=check
  shift
fi
[[ $# -gt 0 ]] || usage

READELF_TOOL="${READELF:-readelf}"
command -v "$READELF_TOOL" >/dev/null 2>&1 || {
  echo "error: readelf is required to validate AArch64 release binaries" >&2
  exit 1
}

STRIP_TOOL="${AARCH64_STRIP:-}"
if [[ "$MODE" == strip ]]; then
  if [[ -z "$STRIP_TOOL" ]]; then
    if command -v aarch64-linux-gnu-strip >/dev/null 2>&1; then
      STRIP_TOOL="$(command -v aarch64-linux-gnu-strip)"
    elif command -v llvm-strip >/dev/null 2>&1; then
      STRIP_TOOL="$(command -v llvm-strip)"
    else
      echo "error: AArch64 strip tool not found; install binutils-aarch64-linux-gnu or llvm, or set AARCH64_STRIP" >&2
      exit 1
    fi
  fi
  [[ -x "$STRIP_TOOL" ]] || {
    echo "error: configured AArch64 strip tool is not executable: $STRIP_TOOL" >&2
    exit 1
  }
fi

check_architecture() {
  local binary="$1" header
  [[ -f "$binary" && -x "$binary" ]] || {
    echo "error: release binary is missing or not executable: $binary" >&2
    return 1
  }
  header="$("$READELF_TOOL" -h "$binary" 2>&1)" || {
    echo "error: cannot inspect ELF header for $binary: $header" >&2
    return 1
  }
  grep -Eq 'Machine:[[:space:]]+AArch64' <<<"$header" || {
    echo "error: release binary is not AArch64: $binary" >&2
    return 1
  }
}

check_debug_sections() {
  local binary="$1" sections
  sections="$("$READELF_TOOL" -SW "$binary" 2>&1)" || {
    echo "error: cannot inspect ELF sections for $binary: $sections" >&2
    return 1
  }
  if grep -Eq '\.(debug_|zdebug_)' <<<"$sections"; then
    echo "error: release binary still contains .debug_* or .zdebug_* sections: $binary" >&2
    return 1
  fi
}

for binary in "$@"; do
  if [[ "$MODE" == strip ]]; then
    # Fail before touching a staging file if it is not the expected target ELF.
    check_architecture "$binary"
    if ! "$STRIP_TOOL" --strip-unneeded "$binary"; then
      echo "error: --strip-unneeded failed for staged release binary: $binary (tool: $STRIP_TOOL)" >&2
      exit 1
    fi
    check_architecture "$binary"
    check_debug_sections "$binary"
  else
    check_architecture "$binary"
    check_debug_sections "$binary"
  fi
done
