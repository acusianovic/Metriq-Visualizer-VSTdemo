#!/bin/bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
VERSION_FILE="${SCRIPT_DIR}/VST_VERSION.txt"
BUILD_DIR="${SCRIPT_DIR}/build"

if [[ ! -f "${VERSION_FILE}" ]]; then
    echo "Missing version file: ${VERSION_FILE}" >&2
    exit 1
fi

current_version="$(tr -d '[:space:]' < "${VERSION_FILE}")"
if [[ ! "${current_version}" =~ ^([0-9]+)\.([0-9]+)\.([0-9]+)$ ]]; then
    echo "Invalid version in ${VERSION_FILE}: ${current_version}" >&2
    exit 1
fi

major="${BASH_REMATCH[1]}"
minor="${BASH_REMATCH[2]}"
patch="${BASH_REMATCH[3]}"
next_version="${major}.${minor}.$((patch + 1))"

printf '%s\n' "${next_version}" > "${VERSION_FILE}"
echo "Bumped VST version: ${current_version} -> ${next_version}"

cmake -S "${SCRIPT_DIR}" -B "${BUILD_DIR}" "$@"
cmake --build "${BUILD_DIR}" --config Release --target install_vst3
