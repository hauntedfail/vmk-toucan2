#!/bin/sh
# SPDX-License-Identifier: MIT
# Tests for the macOS pinch helper (host/macos): unit tests of the pure logic,
# then the built app's own self-test. No other application is touched and no
# permission is needed.
set -eu

repo_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir="${repo_dir}/build/host-app-tests"

if [ "$(uname -s)" != "Darwin" ] || ! command -v swiftc >/dev/null 2>&1; then
    echo "pinch helper core: SKIPPED (needs macOS with swiftc)"
    exit 0
fi

mkdir -p "${build_dir}"
swiftc -swift-version 5 -warnings-as-errors -O \
    "${repo_dir}"/host/macos/Sources/Core/*.swift \
    "${repo_dir}/host/macos/Tests/main.swift" \
    -o "${build_dir}/core-tests"
"${build_dir}/core-tests"

# The built app against the running macOS: key events are handed to it
# directly and the gestures go to its own process only. Needs a login session
# with a window server; set HOST_APP_SKIP_SELF_TEST=1 where there is none.
if [ "${HOST_APP_SKIP_SELF_TEST:-0}" = "1" ]; then
    echo "pinch helper self-test: SKIPPED (HOST_APP_SKIP_SELF_TEST=1)"
    exit 0
fi
BUILD_DIR="${build_dir}" "${repo_dir}/host/macos/build.sh" >/dev/null
"${build_dir}/host-macos/Toucan 2 Helper.app/Contents/MacOS/Toucan2Helper" --self-test
