#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."

# Run inside a CI job container or while building its Docker image.
: "${GITHUB_PATH:?This installer requires the CI job GITHUB_PATH file}"
: "${RUNNER_TEMP:?This installer requires the CI job RUNNER_TEMP directory}"
cat /etc/os-release
mapfile -t packages < scripts/apt-packages.txt
if [[ $(id -u) == 0 ]]; then
    elevate=()
elif command -v sudo >/dev/null && sudo -n true; then
    elevate=(sudo -n)
else
    echo "CI dependency installation requires root or non-interactive sudo inside the job container" >&2
    exit 1
fi

"${elevate[@]}" apt-get update
"${elevate[@]}" env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "${packages[@]}"

# Keep Python tooling out of system Python (including PEP 668 environments).
venv="$RUNNER_TEMP/iqscope-ci-venv"
/usr/bin/python3 -m venv "$venv"
"$venv/bin/python" -m pip install --disable-pip-version-check 'lizard==1.17.31'
printf '%s\n' "$venv/bin" >> "$GITHUB_PATH"
export PATH="$venv/bin:$PATH"

# Fail in the dependency step if the selected image cannot satisfy the SDK.
scripts/bootstrap.sh --check
cmake --version
