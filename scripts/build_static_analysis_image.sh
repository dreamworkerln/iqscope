#!/usr/bin/env bash
set -euo pipefail

repo_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
context=$(mktemp -d)
trap 'rm -rf -- "$context"' EXIT

cp "$repo_dir/ci/Dockerfile.static-analysis" "$context/Dockerfile"
cp "$repo_dir/ci/static-analysis-requirements.txt" "$context/requirements.txt"
curl --fail --location --silent --show-error --retry 2 \
    https://codeload.github.com/cppcheck-opensource/cppcheck/tar.gz/refs/tags/2.23.0 \
    -o "$context/cppcheck-2.23.0.tar.gz"

mkdir "$context/clang-packages"
while read -r checksum url; do
    filename=${url##*/}
    curl --fail --location --silent --show-error --retry 2 \
        "$url" -o "$context/clang-packages/$filename"
    printf '%s  %s\n' "$checksum" "$filename" >> "$context/clang-packages/SHA256SUMS"
done < "$repo_dir/ci/static-analysis-clang-packages.txt"

jobs=$(bash "$repo_dir/ci/parallel_jobs.sh")
docker build --pull=false --build-arg "CPPCHECK_BUILD_JOBS=$jobs" \
    --tag iqscope-ci:analysis "$context"
