#!/usr/bin/env bash
# Build Super Mario Galaxy 2 from the extracted disc: translate main.dol to C++, write the data initializer and the
# build shards, then configure and compile the runtime with them.
# Why: tools/build/local-build.sh is Wiicompiled's Mario Kart Wii pipeline (Retro Rewind, launcher identities); this
# is the same sequence of translator commands for recomp/games/smg2, without the product logic.
# Usage: tools/build/build.sh [--skip-translate] [--jobs N] [--translated-jobs N]
#   Reads the DOL from game/sys/main.dol (the manifest's input). Output: build/smg2/generated (C++),
#   build/smg2/native (CMake). Needs the .NET 8 SDK 8.0.4xx+ (DOTNET_ROOT or ~/.dotnet), clang, cmake, ninja.
#   Each translated shard takes about 2 GiB to compile: --translated-jobs bounds that pool (default 2).
set -euo pipefail

main() {
    local root skip_translate=0 jobs translated_jobs=2
    root=$(cd "$(dirname "$0")/../.." && pwd)
    jobs=$(nproc)
    while (($#)); do
        case $1 in
            --skip-translate) skip_translate=1 ;;
            --jobs) jobs=$2; shift ;;
            --translated-jobs) translated_jobs=$2; shift ;;
            -h | --help) sed -n '2,9p' "$0"; return 0 ;;
            *) echo "build.sh: unknown option $1" >&2; return 2 ;;
        esac
        shift
    done

    local project=$root/recomp/games/smg2/recomp.yml
    local generated=$root/build/smg2/generated
    local native=$root/build/smg2/native
    local dotnet_root=${DOTNET_ROOT:-$HOME/.dotnet}
    local cli=$root/recomp/translator/src/Translator.Cli/bin/Release/net8.0/Translator.Cli.dll
    export DOTNET_ROOT=$dotnet_root
    translator() { "$dotnet_root/dotnet" "$cli" "$@"; }

    [[ -f $root/game/sys/main.dol ]] || { echo "build.sh: no game/sys/main.dol (extract the disc and link it as game/)" >&2; return 1; }

    echo "== build the translator"
    "$dotnet_root/dotnet" build "$root/recomp/translator/src/Translator.Cli/Translator.Cli.csproj" -c Release --nologo -v quiet

    if ((!skip_translate)); then
        echo "== translate main.dol"
        translator translate-recursive 0x80004050 --project "$project" \
            --outdir "$generated/functions" --output-metadata "$generated/base_translation.json" \
            --threads "$jobs"
    fi

    echo "== data initializer and RuntimeConfig.h"
    translator generate-data-init --project "$project"

    echo "== build shards"
    # Not deleted first: the emitter rewrites only the shards whose content changed and prunes the stale ones, and
    # base_common_shard_map.json keeps the shard boundaries, so a change rebuilds only the shards it touches.
    translator emit-build-shards --project "$project" --base-metadata "$generated/base_translation.json" \
        --base-functions-dir "$generated/functions" --native-source-dir "$root/runtime/src" \
        --out "$generated/build_shards"

    echo "== configure"
    local launcher=()
    # The sloppiness ccache needs to cache what compiles with a precompiled header (runtime/CMakeLists.txt).
    local cc="env;CCACHE_SLOPPINESS=pch_defines,time_macros;ccache"
    command -v ccache > /dev/null && launcher=("-DCMAKE_C_COMPILER_LAUNCHER=$cc" "-DCMAKE_CXX_COMPILER_LAUNCHER=$cc")
    # lld: the default linker is slow on an executable this size. Compile commands go out for clangd below.
    cmake -S "$root/runtime" -B "$native" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ "${launcher[@]}" -DCMAKE_LINKER_TYPE=LLD \
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
        -DMKW_TRANSLATED_COMPILE_JOBS="$translated_jobs" -DMKW_BUILD_PLATFORM_TESTS=OFF \
        -DMKW_GENERATED_DIR="$generated" \
        -DMKW_TRANSLATED_SHARD_MANIFEST="$generated/build_shards/shards.cmake"

    # clangd reads build/compile_commands.json: the hand-written runtime only (the generated shards, ~360 MB, would
    # keep its index busy for hours) and without the ccache prefix (clangd takes argv[0] as the compiler).
    jq --arg runtime "$root/runtime/" \
        '[.[] | select(.file | startswith($runtime)) | .command |= sub("^\\S*ccache "; "")]' \
        "$native/compile_commands.json" > "$root/build/compile_commands.json"

    echo "== compile"
    cmake --build "$native" --target WiiCompiled --parallel "$jobs"
}

main "$@"; exit
