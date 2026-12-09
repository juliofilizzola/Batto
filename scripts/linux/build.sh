#!/usr/bin/env bash
# Builds the native Linux app (C++, CMake) and copies the executable to publish/linux-x64/batto.
# Needs cmake (3.25+), ninja, a C++20 compiler, pkg-config and libsystemd development files.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
NATIVE="${ROOT}/src/Batto.Native"
BUILD="${NATIVE}/build/linux"
OUT="${ROOT}/publish/linux-x64"

for tool in cmake ninja pkg-config; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "error: ${tool} not found. Install it and run the build again." >&2
        exit 1
    fi
done

echo ">>> Configuring ${BUILD}"
cmake -S "$NATIVE" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release

echo ">>> Building"
cmake --build "$BUILD"

echo ">>> Testing"
ctest --test-dir "$BUILD" --output-on-failure

mkdir -p "$OUT"
install -m755 "${BUILD}/batto" "${OUT}/batto"
echo ">>> Done: ${OUT}/batto"
