#!/usr/bin/env bash
set -euo pipefail
mapfile -t packages < "$(dirname "${BASH_SOURCE[0]}")/apt-packages.txt"
case "${1:---check}" in
    --check)
        missing=0
        for command in gcc g++ clang clang++ cmake ninja pkg-config clang-format clang-tidy cppcheck lizard; do
            if path=$(command -v "$command"); then printf '%s: %s\n' "$command" "$path"
            else printf 'MISSING: %s\n' "$command"; missing=1; fi
        done
        for module in fftw3f spdlog gtest; do
            if version=$(pkg-config --modversion "$module" 2>/dev/null); then printf '%s: %s\n' "$module" "$version"
            else printf 'NOT FOUND by pkg-config: %s\n' "$module"; missing=1; fi
        done
        probe_dir=$(mktemp -d)
        trap 'rm -rf -- "$probe_dir"' EXIT
        cat > "$probe_dir/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.24)
project(IQScopeQtCheck LANGUAGES CXX)
find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets OpenGLWidgets)
message(STATUS "Qt ${Qt6_VERSION}: Widgets, OpenGLWidgets")
EOF
        if output=$(cmake -S "$probe_dir" -B "$probe_dir/build" 2>&1); then
            printf '%s\n' "$output" | sed -n '/^-- Qt /p'
        else
            printf '%s\n' "$output" >&2
            missing=1
        fi
        exit "$missing"
        ;;
    --install)
        # Explicit operator action only; CI uses its own installer.
        sudo apt-get update
        sudo apt-get install "${packages[@]}"
        printf '%s\n' 'Install Lizard separately in your preferred Python environment (e.g. pipx install lizard==1.17.31).'
        ;;
    *) echo "Usage: $0 [--check|--install]" >&2; exit 2 ;;
esac
