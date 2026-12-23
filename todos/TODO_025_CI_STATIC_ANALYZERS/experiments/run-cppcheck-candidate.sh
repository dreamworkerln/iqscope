#!/usr/bin/env bash
set -euo pipefail

experiment_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
repo_dir=$(cd "$experiment_dir/../../.." && pwd)

if [[ $(cppcheck --version) != 'Cppcheck 2.23.0' ]]; then
    printf 'This experiment requires Cppcheck 2.23.0. Use iqscope-ci:toolchain-test.\n' >&2
    exit 2
fi
exec bash "$repo_dir/ci/run_local_ci.sh" --stage cppcheck
