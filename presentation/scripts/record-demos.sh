#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
DEMOS_DIR="${REPO_ROOT}/presentation/public/demos"

if ! command -v asciinema >/dev/null 2>&1; then
  echo "error: asciinema is not installed or not on PATH" >&2
  exit 1
fi

mkdir -p "${DEMOS_DIR}"
cd "${REPO_ROOT}"

asciinema rec --overwrite \
  -c "python3 presentation/scripts/demo-shell.py" \
  "${DEMOS_DIR}/shell-help.cast"

python3 presentation/scripts/add-shell-markers.py "${DEMOS_DIR}/shell-help.cast"
