#!/usr/bin/env bash
set -euo pipefail

script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
cd "$script_dir/.."

build_release() {
    if [[ -x build/ci-venv/bin/cmake ]]; then
        export PATH="$PWD/build/ci-venv/bin:$PATH"
    fi

    cmake --preset release -DCMAKE_CXX_COMPILER=g++ -DBUILD_TESTING=OFF
    cmake --build --preset release --target iqscope

    local binary=build/release/iqscope
    local archive=build/iqscope-local-release.tar.gz
    QT_QPA_PLATFORM=offscreen timeout 15s "$binary" --smoke-test
    tar -czf "$archive" -C build/release iqscope
    printf 'Smoke test passed.\nExecutable: %s\nArchive: %s\n' "$PWD/$binary" "$PWD/$archive"
}

build_release 2>&1 | tee "$script_dir/build_local_release.log"
