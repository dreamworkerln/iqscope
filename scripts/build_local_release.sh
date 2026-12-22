#!/usr/bin/env bash
set -euo pipefail

script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
cd "$script_dir/.."

build_release() (
    local commit branch base_image scratch binary archive dockerfile
    local -a inputs=(CMakeLists.txt CMakePresets.json cmake include src)
    dockerfile=ci/Dockerfile.ubuntu-22.04-release
    inputs+=("$dockerfile" ci/parallel_jobs.sh)
    commit=$(git rev-parse HEAD)
    branch=$(git symbolic-ref --quiet --short HEAD || printf detached)
    if [[ $(git rev-parse HEAD) != "$commit" ]]; then
        printf 'HEAD changed while selecting the release source.\n' >&2
        exit 1
    fi
    if [[ -n $(GIT_OPTIONAL_LOCKS=0 git status --porcelain --untracked-files=all -- "${inputs[@]}") ]]; then
        printf 'Commit the release inputs before building.\n' >&2
        exit 1
    fi

    base_image=$(docker image inspect ubuntu:22.04 --format '{{.Id}} ({{.Os}}/{{.Architecture}})')
    printf 'Release source: %s\nUbuntu 22.04 base: %s\n' "$commit" "$base_image"

    mkdir -p build
    scratch=$(mktemp -d "$PWD/build/.ubuntu-22.04-release.XXXXXX")
    trap 'rm -rf -- "$scratch"' EXIT
    git archive "$commit" -- "${inputs[@]}" | docker build --pull=false \
        --platform linux/amd64 --file "$dockerfile" --target artifacts \
        --build-arg "IQSCOPE_GIT_SHA=$commit" --build-arg "IQSCOPE_GIT_BRANCH=$branch" \
        --output "type=local,dest=$scratch/artifacts" -

    test -x "$scratch/artifacts/iqscope"
    test -s "$scratch/artifacts/iqscope-local-release.tar.gz"
    install -d -m 700 "$scratch/runtime" "$scratch/config" "$scratch/data" "$scratch/cache"
    QT_QPA_PLATFORM=offscreen XDG_RUNTIME_DIR="$scratch/runtime" XDG_CONFIG_HOME="$scratch/config" \
        XDG_DATA_HOME="$scratch/data" XDG_CACHE_HOME="$scratch/cache" \
        timeout 15s "$scratch/artifacts/iqscope" --smoke-test

    binary="$PWD/build/ubuntu-22.04-release/iqscope"
    archive="$PWD/build/iqscope-local-release.tar.gz"
    mkdir -p "$(dirname "$binary")"
    mv -f -- "$scratch/artifacts/iqscope" "$binary"
    mv -f -- "$scratch/artifacts/iqscope-local-release.tar.gz" "$archive"
    printf 'Host offscreen smoke test passed.\nExecutable: %s\nArchive: %s\n' "$binary" "$archive"
)

build_release 2>&1 | tee "$script_dir/build_local_release.log"
