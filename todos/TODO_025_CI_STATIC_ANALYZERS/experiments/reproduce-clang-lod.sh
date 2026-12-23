#!/usr/bin/env bash
set -euo pipefail

repo_dir=$(git -C "$(dirname "${BASH_SOURCE[0]}")" rev-parse --show-toplevel)
baseline=3f728c58076b265c98b412703bd69e91bbd9493d
report=$(mktemp -d "${TMPDIR:-/tmp}/iqscope-clang-lod.XXXXXX")
printf 'Report: %s\n' "$report"
mkdir "$report/source"
git -C "$repo_dir" archive "$baseline" | tar -xf - -C "$report/source"
printf '%s\n' "$baseline" > "$report/head"

cat > "$report/probe.cpp" <<'CPP'
#include "StftPrefetch.hpp"

#include <cfenv>
#include <cstdio>

int main() {
    std::feclearexcept(FE_ALL_EXCEPT);
    const auto lod = iqscope::app::chooseStftLod(79, 10, 3);
    const bool invalid = std::fetestexcept(FE_INVALID) != 0;
    std::printf("LOD=%u FE_INVALID=%d\n", static_cast<unsigned>(lod.value_or(255)), invalid);
}
CPP

docker run --rm --pull=never --network=none --entrypoint bash \
    --user "$(id -u):$(id -g)" \
    --mount "type=bind,source=$report,target=/report" \
    iqscope-ci:analysis -c '
        set -euo pipefail
        cd /report/source
        flags=(-std=c++20 -DNDEBUG -ffunction-sections -fdata-sections -Iinclude -Isrc/app)
        source_file=src/app/StftPrefetch.cpp

        for compiler in /usr/bin/clang++ clang++; do
            major=$("$compiler" -dumpversion)
            "$compiler" --version | sed -n "1p"
            for level in 0 1 3; do
                "$compiler" "${flags[@]}" "-O$level" "$source_file" /report/probe.cpp \
                    -Wl,--gc-sections -o /tmp/lod
                printf -- "-O%s: " "$level"
                /tmp/lod
            done
            "$compiler" "${flags[@]}" -O1 -S -emit-llvm "$source_file" -o "/report/clang-$major.ll"
            "$compiler" "${flags[@]}" -O1 -S "$source_file" -o "/report/clang-$major.s"
        done

        printf "\nClang 18 with ASan and UBSan\n"
        /usr/bin/clang++ "${flags[@]}" -O1 -g -fsanitize=address,undefined \
            -fno-sanitize-recover=all "$source_file" /report/probe.cpp \
            -Wl,--gc-sections -o /tmp/lod-sanitized
        ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 /tmp/lod-sanitized

        printf "\nCode generation from the same Clang 18 IR\n"
        clang18=$(/usr/bin/clang++ -dumpversion)
        awk "
            /^target / || /^attributes / { print; next }
            /^declare .*@(__gxx_personality_v0|log2l|llvm\\.floor\\.f80)\\(/ { print; next }
            /^define .*chooseStftLod/ { in_function = 1 }
            in_function { print }
            in_function && /^}/ { in_function = 0 }
        " "/report/clang-$clang18.ll" > /report/chooseStftLod-clang18.ll

        for compiler in /usr/bin/clang++ clang++; do
            "$compiler" --version | sed -n "1p"
            "$compiler" -O1 -Xclang -disable-llvm-passes -x ir -c \
                /report/chooseStftLod-clang18.ll -o /tmp/lod.o
            "$compiler" "${flags[@]}" -O1 /report/probe.cpp /tmp/lod.o -o /tmp/lod-from-ir
            /tmp/lod-from-ir
        done
    ' 2>&1 | tee "$report/report.log"
