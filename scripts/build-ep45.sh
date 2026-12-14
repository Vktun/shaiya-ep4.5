#!/usr/bin/env bash
# Build the pinned upstream reference without modifying its tracked files.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
SOURCE="$ROOT/references/core/Eternity"
BUILD="$ROOT/build/ep45-baseline"
EXPECTED=9388749c5ceade45b2bf53ed12ec21dd8ad56579
JOBS="${EP45_BUILD_JOBS:-2}"

if [[ "${1:-}" == "--help" ]]; then
  printf '%s\n' 'Usage: bash scripts/build-ep45.sh' 'EP45_BUILD_JOBS defaults to 2. Initialize references/core/Eternity first.'
  exit 0
fi
if (( $# != 0 )); then
  printf '%s\n' 'Unexpected arguments; use --help.' >&2
  exit 2
fi
if [[ ! "$JOBS" =~ ^[1-9][0-9]*$ ]]; then
  printf '%s\n' 'EP45_BUILD_JOBS must be a positive integer.' >&2
  exit 2
fi
for cmd in git cmake ninja ctest sha256sum tee; do
  command -v "$cmd" >/dev/null || { echo "Missing dependency: $cmd" >&2; exit 2; }
done
if [[ ! -f "$SOURCE/CMakeLists.txt" || ! -e "$SOURCE/.git" ]]; then
  echo 'Initialize: git submodule update --init -- references/core/Eternity' >&2
  exit 2
fi
ACTUAL="$(git -C "$SOURCE" rev-parse HEAD)"
if [[ "$ACTUAL" != "$EXPECTED" ]]; then
  echo "Wrong Eternity version: $ACTUAL (expected $EXPECTED)" >&2
  exit 2
fi
if [[ -n "$(git -C "$SOURCE" status --porcelain --untracked-files=no)" ]]; then
  echo 'Reference has tracked changes; refusing to build an unverified baseline.' >&2
  exit 2
fi
mkdir -p "$BUILD/logs"
{
  echo "Eternity commit: $ACTUAL"
  cmake --version
  ninja --version
  (cd "$SOURCE" && sha256sum -c SHA256SUMS)
  cmake -S "$SOURCE" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
  cmake --build "$BUILD" --parallel "$JOBS"
  ctest --test-dir "$BUILD" --output-on-failure --no-tests=error
  test -x "$BUILD/eternity-server"
  echo 'Baseline build and enabled CTest tests passed. Private-asset and live gameplay tests are separate.'
} 2>&1 | tee "$BUILD/logs/baseline.log"
