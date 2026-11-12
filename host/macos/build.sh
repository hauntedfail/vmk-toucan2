#!/bin/sh
# SPDX-License-Identifier: MIT
# Build "Toucan 2 Helper.app" with the Swift compiler alone (no Xcode project).
#
#   host/macos/build.sh            -> build/host-macos/Toucan 2 Helper.app
#
# The bundle is signed ad hoc. macOS ties the Accessibility permission of an
# ad-hoc signed app to its exact contents, so the permission has to be granted
# again after every rebuild.
set -eu

here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo_dir=$(CDPATH= cd -- "${here}/../.." && pwd)
out_dir="${BUILD_DIR:-${repo_dir}/build}/host-macos"
app="${out_dir}/Toucan 2 Helper.app"

rm -rf "${app}"
mkdir -p "${app}/Contents/MacOS"
cp "${here}/Info.plist" "${app}/Contents/Info.plist"

swiftc -swift-version 5 -O -target arm64-apple-macos13.0 \
    "${here}"/Sources/Core/*.swift "${here}"/Sources/App/*.swift \
    -o "${app}/Contents/MacOS/Toucan2Helper"

# Hardened runtime: the dynamic loader ignores DYLD_INSERT_LIBRARIES for the
# app, so another process cannot load code into it and borrow its
# Accessibility permission.
codesign --force --options runtime --sign - --identifier local.toucan2.helper "${app}"
codesign --verify --strict "${app}"
echo "==> ${app}"
