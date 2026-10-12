#!/usr/bin/env bash
# Golden-trace regression wrapper (see scripts/run_golden.py).
set -euo pipefail
exec python3 "$(cd "$(dirname "$0")" && pwd)/run_golden.py" "$@"
