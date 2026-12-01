#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Build the stock Shell and PCI UFS stack for the separate QEMU storage test.
set -eo pipefail
donor=$(realpath "${1:?Xiaomi 14T checkout}")
work=$(realpath -m "${2:?new build directory}")
pkg=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
base="$donor/mu/Mu_Basecore"
test "$(git -C "$base" rev-parse HEAD)" = 7e2a44a7129856365a8d71eff83de38877b47e66
mkdir -p "$work/Conf"
cd "$work"
export WORKSPACE="$work" EDK_TOOLS_PATH="$base/BaseTools"
export PACKAGES_PATH="$pkg:$base" PYTHON_COMMAND=python3 RECONFIG=FALSE
export CLANGPDB_AARCH64_PREFIX="$(dirname "$(command -v clang)")/"
source "$EDK_TOOLS_PATH/BuildEnv"
build -p ShellPkg/ShellPkg.dsc -a AARCH64 -b RELEASE -t CLANGPDB \
    -n "${BUILD_JOBS:-8}" -m ShellPkg/Application/Shell/Shell.inf
build -p StorageEmulator.dsc -a AARCH64 -b RELEASE -t CLANGPDB -n "${BUILD_JOBS:-8}"
