#!/usr/bin/env bash
set -euo pipefail

available=$(nproc)
printf '%s\n' "$((available > 2 ? available - 2 : 1))"
