#!/bin/sh
# SPDX-License-Identifier: MIT
#
# Create a ZMK west workspace that can build this repository.
#
# Usage:
#   scripts/setup-workspace.sh [workspace-dir]
#
# Default workspace directory: $HOME/zmk-toucan2
#
# Requirements:
#   - west in PATH (e.g. from a Python venv)
#   - the Python dependencies from Zephyr's requirements-base.txt
#     (install them into the same venv, see docs/INSTALL.md)
#
# Why a copied manifest: this repository root is itself a ZMK module
# (zephyr/module.yml). A module directory cannot also be a west workspace top
# directory, so the workspace uses a tiny local manifest repo that contains a
# copy of config/west.yml. ZMK is built with
#   -DZMK_CONFIG=<this repo>/config -DZMK_EXTRA_MODULES=<this repo>
# so the config and module stay in this repository.
set -eu

repo_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
workspace=${1:-"$HOME/zmk-toucan2"}
west_bin=${WEST:-west}

command -v "${west_bin}" >/dev/null 2>&1 || {
    echo "west not found in PATH; activate the Python venv first" >&2
    exit 1
}

echo "==> workspace: ${workspace}"
mkdir -p "${workspace}/config"
cp "${repo_dir}/config/west.yml" "${workspace}/config/west.yml"

cd "${workspace}"
if [ ! -d .west ]; then
    "${west_bin}" init -l config
fi
"${west_bin}" update
"${west_bin}" zephyr-export

cat <<EOF

Workspace ready: ${workspace}

Build both halves:
  cd "${repo_dir}"
  export ZEPHYR_SDK_INSTALL_DIR=<path to zephyr-sdk-0.16.8>
  ZMK_APP=${workspace}/zmk/app scripts/build.sh

Record the pinned dependency commits with:
  ${west_bin} manifest --freeze
EOF
