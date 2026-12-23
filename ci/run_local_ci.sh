#!/usr/bin/env bash
set -euo pipefail
ci_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
cd "$ci_dir/.."
stages=(environment gcc clang format tidy cppcheck complexity asan-ubsan tsan)

ci_jobs() { bash "$ci_dir/parallel_jobs.sh"; }

run_build() {
    local preset=$1 jobs
    jobs=$(ci_jobs)
    cmake --preset "$preset"
    cmake --build --preset "$preset" --parallel "$jobs"
    ctest --preset "$preset" --parallel "$jobs"
}
source_files() { find src include tests -type f \( -name '*.cpp' -o -name '*.hpp' -o -name '*.h' \) -print0; }
check_format() (
    local file formatted result=0
    formatted=$(mktemp)
    trap 'rm -f -- "$formatted"' EXIT
    while IFS= read -r -d '' file; do
        if clang-format --dry-run --Werror -- "$file"; then
            continue
        fi
        result=1
        if clang-format -- "$file" > "$formatted"; then
            diff -u --label "a/$file" --label "b/$file" -- "$file" "$formatted" \
                || [[ $? == 1 ]] || return 2
        fi
    done
    return "$result"
)
run_stage() {
    local jobs
    echo "=== $1 ==="
    case "$1" in
        environment)
            printf '[iqscope-ci] parallel jobs: %s\n' "$(ci_jobs)"
            scripts/bootstrap.sh --check
            ;;
        gcc|clang|asan-ubsan|tsan) run_build "$1" ;;
        format) source_files | check_format ;;
        tidy)
            jobs=$(ci_jobs)
            cmake --preset clang
            cmake --build --preset clang --target iqscope_build_info --parallel "$jobs"
            find src tests -type f -name '*.cpp' -print0 \
                | xargs -0 -r -n 1 -P "$jobs" clang-tidy -p build/clang
            ;;
        cppcheck)
            jobs=$(ci_jobs)
            cmake --preset gcc
            cmake --build --preset gcc --target iqscope_build_info --parallel "$jobs"
            mkdir -p build/gcc/cppcheck
            cppcheck -j "$jobs" --cppcheck-build-dir=build/gcc/cppcheck \
                --project=build/gcc/compile_commands.json --library=googletest \
                --enable=warning,style,performance,portability \
                --inconclusive --inline-suppr --error-exitcode=1 --suppress=missingIncludeSystem \
                --suppress-xml="$ci_dir/cppcheck-suppressions.xml" -i "$PWD/build"
            ;;
        complexity) lizard -t "$(ci_jobs)" -l cpp -C 10 -L 80 -a 5 src include ;;
        *) echo "Unknown stage: $1" >&2; return 2 ;;
    esac
}
mode=${1:---full}
case "$mode" in
    --list-stages) printf '%s\n' "${stages[@]}" ;;
    --stage) [[ $# == 2 ]] || exit 2; run_stage "$2" ;;
    --full|--quick)
        [[ $# -le 1 || ( "$mode" == --full && $# == 2 && "$2" == --skip-tsan ) ]] || exit 2
        for stage in "${stages[@]}"; do
            if [[ ( "$mode" == --quick && "$stage" =~ ^(tidy|asan-ubsan|tsan)$ ) ||
                  ( "$stage" == tsan && "${2:-}" == --skip-tsan ) ]]; then
                printf '[iqscope-ci] stage %s SKIPPED by profile\n' "$stage"
                continue
            fi
            # A separate Bash preserves errexit and pipefail during the status check.
            if bash "$ci_dir/run_local_ci.sh" --stage "$stage"; then
                printf '[iqscope-ci] stage %s PASS\n' "$stage"
            else
                code=$?
                case "$stage" in
                    format|complexity)
                        printf '[iqscope-ci] stage %s WARNING (exit %s; non-blocking)\n' "$stage" "$code" >&2
                        ;;
                    *)
                        printf '[iqscope-ci] stage %s FAIL (exit %s)\n' "$stage" "$code" >&2
                        exit "$code"
                        ;;
                esac
            fi
        done
        ;;
    *) echo "Usage: $0 [--full [--skip-tsan] | --quick | --list-stages | --stage NAME]" >&2; exit 2 ;;
esac
