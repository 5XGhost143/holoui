#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${REPO_ROOT}/Build"

if [[ ! -x "${BUILD_DIR}/HoloTests" ]]; then
    "${SCRIPT_DIR}/build.sh"
fi

ctest --test-dir "${BUILD_DIR}" --output-on-failure
