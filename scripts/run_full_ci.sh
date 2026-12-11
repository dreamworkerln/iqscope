#!/usr/bin/env bash
set -euo pipefail

script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
cd "$script_dir/.."

run_full_ci() {
    local venv_activate=build/ci-venv/bin/activate
    if [[ -f "$venv_activate" ]]; then
        source "$venv_activate" || return "$?"
    fi

    bash ci/run_local_ci.sh --full
}

# Keep the CI exit status and log both output streams.
run_full_ci 2>&1 | tee "$script_dir/run_full_ci.log"
