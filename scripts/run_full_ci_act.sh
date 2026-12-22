#!/usr/bin/env bash
set -euo pipefail

repo_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
image=iqscope-ci:2
usage() { printf 'Usage: %s [full|quick]\n' "$0" >&2; }
if (( $# > 1 )); then
    usage
    exit 2
fi
profile=${1:-full}
case "$profile" in
    full) log="$repo_dir/scripts/run_full_ci_act.log" ;;
    quick) log="$repo_dir/scripts/run_quick_ci_act.log" ;;
    *) usage; exit 2 ;;
esac
seccomp=${IQSCOPE_TSAN_SECCOMP:-${XDG_CONFIG_HOME:-$HOME/.config}/gdi/iqscope-tsan-seccomp.json}

run_workflow() (
    if ! command -v act >/dev/null; then
        printf 'act is required to run the IQScope workflow locally.\n' >&2
        exit 1
    fi
    if [[ $profile == full && ( $seccomp != /* || ! -r $seccomp ) ]]; then
        printf 'IQSCOPE_TSAN_SECCOMP must point to a readable absolute path: %s\n' "$seccomp" >&2
        exit 1
    fi
    if ! docker image inspect "$image" >/dev/null; then
        printf 'The GDI CI image must be available in the local Docker engine: %s\n' "$image" >&2
        exit 1
    fi

    # act copies the checkout and respects .gitignore, keeping host build caches out.
    exec act workflow_dispatch \
        --directory "$repo_dir" \
        --workflows "$repo_dir/.github/workflows/ci.yml" \
        --platform "iqscope-ci=$image" \
        --cache-server-addr 127.0.0.1 \
        --input "profile=$profile" \
        --var "IQSCOPE_TSAN_SECCOMP=$seccomp" \
        --env-file /dev/null --secret-file /dev/null --var-file /dev/null --input-file /dev/null \
        --pull=false --bind=false --use-gitignore=true --no-skip-checkout=false --rm
)

run_workflow 2>&1 | tee "$log"
