# rv-tune

An RV32IM instruction-set simulator with a configurable timing model: in-order pipeline, caches and
branch predictor. It runs RISC-V ELF programs, counts cycles, and says which functions, blocks and
source lines lost them and why. Python tools and a React UI compare two runs.

Environment: C++17, Python 3 and Node 20. The validation runs in a Docker image with RISC-V GCC,
Spike and Verilator.

## Validation

| Check | Result |
|---|---|
| [riscv-tests](https://github.com/riscv-software-src/riscv-tests), RV32UI and RV32UM | 50 of 51 pass |
| [riscv-arch-test](https://github.com/riscv-non-isa/riscv-arch-test), I, M and Zifencei, memory compared with Spike | 47 of 47 pass |
| Instruction by instruction against Spike: CoreMark, 19 Embench programs, 2 of this repository's | identical in all 22 |
| Cycles against [Ibex](https://github.com/lowRISC/ibex) RTL under Verilator, same 22 programs | 5 cycles fewer in every program |
| The same on 49 of the riscv-tests | 5 cycles fewer in every test |

The failing test is `ma_data`: rv-tune traps on unaligned loads and stores, which the specification
allows. The 5 cycles are a constant for starting and stopping Ibex, in programs of 0.3 to 6 million cycles.

The cycle comparison covers two versions of Ibex, a two-stage core (`configs/ibex-small.json`) and a
faster three-stage one (`configs/ibex-maxperf.json`). Before it, the timing model was wrong:

| Mean error in cycles, 22 programs | Before | After |
|---|---|---|
| Ibex small | 18.0% (at most 31.9%) | under 0.01% |
| Ibex maxperf | 2.3% (at most 7.7%) | under 0.01% |

"Before" uses the closest settings the old model had. What was missing or wrong:

- jumps and correctly predicted taken branches cost nothing;
- memory accesses and divisions could not hold up the instructions behind them;
- an instruction could wait for `x0`, which is always zero;
- `MULH` and division by zero had no latency of their own.

Building the example programs with GNU `as` also exposed two faults in this repository's own assembler:
`li` always took two instructions, and `.align` was applied within a section, not to the address.
Its output is now byte-identical to GNU's for all six programs, which CI checks.

Files: [`isa_tests.json`](results/isa_tests.json), [`benchmarks.json`](results/benchmarks.json),
[`before_calibration.json`](results/before_calibration.json).

## CoreMark and Embench

Default configuration: 4 KiB two-way instruction and data caches, 10-cycle misses, 256-entry 2-bit
predictor. Stall cycles per instruction, for CoreMark and the programs with the most to show:

| Program | CPI | I-cache | D-cache | Mispredict | Taken branch, jump | Load-use | Mul/div |
|---|---|---|---|---|---|---|---|
| CoreMark | 1.29 | 0.00 | 0.00 | 0.04 | 0.12 | 0.06 | 0.06 |
| nsichneu | 3.68 | 2.02 | 0.00 | 0.18 | 0.15 | 0.33 | 0.00 |
| xgboost | 1.58 | 0.00 | 0.35 | 0.11 | 0.06 | 0.05 | 0.00 |
| ud | 1.49 | 0.00 | 0.00 | 0.15 | 0.08 | 0.00 | 0.27 |
| nettle-sha256 | 1.47 | 0.43 | 0.00 | 0.01 | 0.02 | 0.01 | 0.00 |
| nettle-aes | 1.27 | 0.00 | 0.25 | 0.00 | 0.01 | 0.00 | 0.00 |

Changing one setting at a time, CPI (geometric mean of the 19 Embench programs):

| Size | 512 B | 1 KiB | 2 KiB | 4 KiB | 8 KiB | 16 KiB |
|---|---|---|---|---|---|---|
| Instruction cache | 1.55 | 1.49 | 1.41 | 1.35 | 1.32 | 1.29 |
| Data cache | 1.54 | 1.43 | 1.39 | 1.35 | 1.34 | 1.33 |

| Predictor | none | 16 entries | 64 | 256 | 1,024 | 4,096 |
|---|---|---|---|---|---|---|
| CPI | 1.49 | 1.36 | 1.36 | 1.35 | 1.35 | 1.35 |

- Sixteen predictor entries give most of the gain, because these programs spend their time in a few loops.
- `nsichneu` is long straight-line code. Its CPI stays at 3.68 until the instruction cache reaches 8 KiB,
  then falls to 3.19, and to 2.24 at 16 KiB.
- CoreMark nearly fits in 2 KiB of either cache, so it says little about the memory system.

A tuning example is in [`docs/tuning_walkthrough.md`](docs/tuning_walkthrough.md): swapping two loops of
a matrix multiplication, compiled by GCC, saves 5% of the cycles with a 4 KiB data cache and 40% with 2 KiB.

## What I learned

- My own 52 compliance tests passed from the start, and so did nearly all the official ones. The errors
  were in the timing, which no test of results can see. Only real hardware code (RTL) showed them.
- Comparing on small tests was as useful as on benchmarks: division by zero hardly occurs in the
  benchmarks, but three divisions in a test were 105 cycles off, which gave its latency directly.
- A constant 5-cycle difference is better evidence than a small average error, because errors cannot
  cancel out.
- A homemade assembler can be wrong and still produce programs that run correctly.

## How to run

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
./build/rvtune run programs/build/matmul.elf --timing --config configs/default.json \
    --linemap programs/build/matmul.linemap.csv --json matmul.json
python3 tools/hotspots.py matmul.json
python3 tools/diff_runs.py results/matmul_before.json results/matmul_after.json
(cd ui && npm ci && npm run dev)

ctest --test-dir build                     # 63 test cases
python3 tests/compliance/gen_compliance.py && ./scripts/run_golden.sh
python3 scripts/timing_regression.py && python3 -m pytest tools/tests
```

The validation, in Docker:

```sh
docker build -t rvtune-validation validation && ./validation/fetch.sh
docker run --rm -v "$PWD":/w -w /w rvtune-validation ./validation/run.sh
```

A program ends with the `exit` system call (`a7` = 93, code in `a0`) or by writing to `tohost`. The
report format is in [`docs/json_schema.md`](docs/json_schema.md).

On an Apple M3, CoreMark runs at 84 million instructions per second, or 28 million with the timing model
([`throughput.json`](results/throughput.json)).

## Limitations

- Only Ibex's pipeline is validated. The caches and the 2-bit predictor are not compared with any
  hardware, and neither is the default configuration, so the sweep above shows the model's behaviour.
- Ibex is simulated with memory that answers in one cycle.
- RV32IM only: no compressed, floating-point or atomic instructions, no interrupts, no privileged modes.
- One instruction per cycle, in order. No return-address stack, second-level cache or write-back traffic.
- `FENCE.I` does nothing in the timing model, and the official test for it is left out of the cycle comparison.

MIT licence.
