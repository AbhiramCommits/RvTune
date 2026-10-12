#!/usr/bin/env bash
# Refresh the UI's bundled sample runs from results/ and the program sources.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
dest="$root/ui/public/samples"
mkdir -p "$dest"
cp "$root"/results/matmul_before.json "$root"/results/matmul_after.json \
   "$root"/results/branchy_notaken.json "$root"/results/branchy_2bit.json \
   "$root"/results/run_sum_array.json "$root"/results/run_fib.json "$dest"/
cp "$root"/programs/*.s "$dest"/
echo "copied sample runs and sources into $dest"
