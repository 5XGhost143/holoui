#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${REPO_ROOT}/Build"

CXX_COMPILER="${CXX:-clang++}"
BUILD_TYPE="${BUILD_TYPE:-Release}"

if command -v ninja >/dev/null 2>&1; then
    cmake -S "${REPO_ROOT}" -B "${BUILD_DIR}" -G Ninja \
        -DCMAKE_CXX_COMPILER="${CXX_COMPILER}" \
        -DCMAKE_BUILD_TYPE="${BUILD_TYPE}"
else
    cmake -S "${REPO_ROOT}" -B "${BUILD_DIR}" \
        -DCMAKE_CXX_COMPILER="${CXX_COMPILER}" \
        -DCMAKE_BUILD_TYPE="${BUILD_TYPE}"
fi

cmake --build "${BUILD_DIR}"
