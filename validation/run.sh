#!/bin/sh
# Everything under "Validation" and "CoreMark and Embench" in the README.
set -eu
cd "$(dirname "$0")/.."
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release -DRVTUNE_BUILD_TESTS=OFF >/dev/null
cmake --build build-linux -j4 >/dev/null
make -C programs check
./validation/build_ibex.sh
python3 validation/isa_tests.py --sim build-linux/rvtune
python3 validation/benchmarks.py --sim build-linux/rvtune
