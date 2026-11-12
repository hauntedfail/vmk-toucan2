#!/bin/sh
# SPDX-License-Identifier: MIT
# Copy the built helper to ~/Applications and start it.
set -eu

here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo_dir=$(CDPATH= cd -- "${here}/../.." && pwd)
built="${BUILD_DIR:-${repo_dir}/build}/host-macos/Toucan Pinch.app"
target_dir="${HOME}/Applications"
target="${target_dir}/Toucan Pinch.app"

if [ ! -d "${built}" ]; then
    echo "not built yet: run host/macos/build.sh first" >&2
    exit 1
fi

# Stop a running copy before replacing it.
if pgrep -x ToucanPinch >/dev/null 2>&1; then
    pkill -x ToucanPinch || true
    sleep 1
fi

mkdir -p "${target_dir}"
rm -rf "${target}"
cp -R "${built}" "${target}"
codesign --verify --strict "${target}"
open "${target}"
echo "==> started ${target}"
echo "Allow it under System Settings > Privacy & Security > Accessibility if macOS asks."
