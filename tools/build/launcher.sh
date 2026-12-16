#!/usr/bin/env bash
# Build twoxy-launcher (launcher/), the start screen apart from the game, as build.sh builds the runtime: clang, ccache,
# lld, Ninja, and build/launcher/compile_commands.json for clangd.
# Usage: tools/build/launcher.sh [--debug]   Output: build/launcher/twoxy-launcher
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
type=Release
[[ ${1:-} == --debug ]] && type=Debug
args=(-S "$root/launcher" -B "$root/build/launcher" -G Ninja -DCMAKE_BUILD_TYPE=$type
      -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld)
command -v ccache > /dev/null && args+=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
cmake "${args[@]}" > /dev/null
ninja -C "$root/build/launcher"
