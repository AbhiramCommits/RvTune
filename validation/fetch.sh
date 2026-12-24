#!/bin/sh
# The official tests and benchmarks, at fixed versions. None of them is part of this repository.
set -eu
cd "$(dirname "$0")"
mkdir -p vendor
get() {  # directory, repository, commit
  [ -d "vendor/$1" ] && return
  git init -q "vendor/$1"
  git -C "vendor/$1" fetch -q --depth 1 "https://github.com/$2" "$3"
  git -C "vendor/$1" checkout -q FETCH_HEAD
}
get riscv-tests riscv-software-src/riscv-tests d11abcf43810c3f3abcb3e033d4b7de165cd07e7
get riscv-arch-test riscv-non-isa/riscv-arch-test 9bceaf5c02fa1131625bc6228b834e9e884c5801
get coremark eembc/coremark 96a71e474305e2ba177bcc5427a46f5429582bc8
get embench-iot embench/embench-iot 09c2ed8c3b7008c95d08b038de4a3f6dc103ed70
get ibex lowRISC/ibex 222e3759f545a109ba1eb72b6e2b38591fa26606
