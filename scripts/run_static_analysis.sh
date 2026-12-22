#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."
image=iqscope-ci:analysis
docker image inspect "$image" >/dev/null

report=$(mktemp -d "${TMPDIR:-/tmp}/iqscope-static-analysis.XXXXXX")
snapshot=$(mktemp)
trap 'rm -f -- "$snapshot"' EXIT
printf 'Reports: %s\n' "$report"

# Include local edits and omit tracked files deleted in the working tree.
git ls-files -z --cached --others --exclude-standard |
    while IFS= read -r -d '' path; do
        if [[ -e "$path" || -L "$path" ]]; then
            printf '%s\0' "$path"
        fi
    done |
    tar --null -cf "$snapshot" -T -
git rev-parse HEAD > "$report/head"
sha256sum < "$snapshot" > "$report/snapshot.sha256"

docker run --rm --pull=never --network=none --entrypoint bash \
    --user "$(id -u):$(id -g)" \
    --mount "type=bind,source=$snapshot,target=/input.tar,readonly" \
    --mount "type=bind,source=$report,target=/report" \
    "$image" -c '
        set -euo pipefail
        mkdir /tmp/iqscope
        tar -xf /input.tar -C /tmp/iqscope
        cd /tmp/iqscope
        {
            clang-tidy --version
            clang-format --version
            cppcheck --version
            lizard --version
        } | tee /report/versions.log
        result=0
        for stage in format tidy cppcheck complexity; do
            if bash ci/run_local_ci.sh --stage "$stage" >"/report/$stage.log" 2>&1; then
                code=0
            else
                code=$?
                result=1
            fi
            printf "%s %s\n" "$stage" "$code" | tee -a /report/status
        done
        exit "$result"
    '
