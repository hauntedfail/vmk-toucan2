#!/bin/sh
# SPDX-License-Identifier: MIT
# Copy the built helper to ~/Applications and start it.
set -eu

here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo_dir=$(CDPATH= cd -- "${here}/../.." && pwd)
built="${BUILD_DIR:-${repo_dir}/build}/host-macos/Toucan 2 Helper.app"
target_dir="${HOME}/Applications"
target="${target_dir}/Toucan 2 Helper.app"

if [ ! -d "${built}" ]; then
    echo "not built yet: run host/macos/build.sh first" >&2
    exit 1
fi

# Stop a running copy before replacing it. "ToucanPinch" is the name the
# helper had in 1.8.0; that copy is removed.
for name in Toucan2Helper ToucanPinch; do
    if pgrep -x "${name}" >/dev/null 2>&1; then
        pkill -x "${name}" || true
        sleep 1
    fi
done

mkdir -p "${target_dir}"
rm -rf "${target}" "${target_dir}/Toucan Pinch.app"
cp -R "${built}" "${target}"
codesign --verify --strict "${target}"

# The app is signed ad hoc, so macOS ties its Accessibility permission to the
# exact build. A permission given to an earlier build looks switched on in
# System Settings but does not apply to this one. Forget it, so macOS asks
# again for the build that is actually installed.
tccutil reset Accessibility local.toucan2.helper >/dev/null 2>&1 || true
open "${target}"
echo "==> started ${target}"
echo "Allow it under System Settings > Privacy & Security > Accessibility if macOS asks."
