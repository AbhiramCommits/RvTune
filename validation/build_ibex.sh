#!/bin/sh
# Ibex as a cycle-accurate simulator: the 2-stage core and the faster 3-stage one.
set -eu
cd "$(dirname "$0")/vendor/ibex"
export MAKEFLAGS=-j4
for config in small maxperf; do
  [ -x "build-$config/Vibex_simple_system" ] && continue
  # shellcheck disable=SC2046
  fusesoc --cores-root=. run --target=sim --setup --build --build-root "/tmp/ibex-$config" \
    lowrisc:ibex:ibex_simple_system $(python3 util/ibex_config.py "$config" fusesoc_opts) \
    > "/tmp/ibex-$config.log" 2>&1 || { tail -40 "/tmp/ibex-$config.log"; exit 1; }
  mkdir -p "build-$config"
  cp "$(find "/tmp/ibex-$config" -name Vibex_simple_system -type f | head -1)" "build-$config/"
done
ls build-*/Vibex_simple_system
