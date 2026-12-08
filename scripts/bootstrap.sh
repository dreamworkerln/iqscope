#!/usr/bin/env bash
set -euo pipefail
packages=(build-essential clang clang-format clang-tidy cppcheck cmake ninja-build pkg-config
          qt6-base-dev libgl1-mesa-dev libfftw3-dev libspdlog-dev libgtest-dev python3 python3-pip)
case "${1:---check}" in
    --check)
        missing=0
        for command in gcc g++ clang clang++ cmake ninja pkg-config clang-format clang-tidy cppcheck lizard; do
            if path=$(command -v "$command"); then printf '%s: %s\n' "$command" "$path"
            else printf 'MISSING: %s\n' "$command"; missing=1; fi
        done
        for module in Qt6Widgets Qt6OpenGLWidgets fftw3f spdlog gtest; do
            if version=$(pkg-config --modversion "$module" 2>/dev/null); then printf '%s: %s\n' "$module" "$version"
            else printf 'NOT FOUND by pkg-config: %s\n' "$module"; missing=1; fi
        done
        exit "$missing"
        ;;
    --install)
        # Explicit operator action only; no installation in CI or CMake.
        sudo apt-get update
        sudo apt-get install "${packages[@]}"
        printf '%s\n' 'Install Lizard separately in your preferred Python environment (e.g. pipx install lizard).'
        ;;
    *) echo "Usage: $0 [--check|--install]" >&2; exit 2 ;;
esac
