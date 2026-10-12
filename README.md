# rv-tune

**rv-tune** is an RV32IM instruction-set simulator with a configurable in-order
pipeline/cache/branch-predictor timing model. It executes statically linked
RISC-V ELF binaries, counts cycles and stall reasons, and attributes those cycles
back to functions, basic blocks and source lines. A Python analysis layer turns
the JSON exports into hotspot tables, basic-block views, annotated source and
run-to-run diffs, and a React + TypeScript UI lets you compare tuning runs
interactively.

```
ELF loader  ->  decoder / interpreter  ->  timing model + counters  ->  JSON export
                                                                          |
                                        hotspots / blocks / srcmap / diff  <-+
                                                                          |
                                                             React + TypeScript UI
```

## Toolchain note (important)

This machine has **no `riscv64-unknown-elf-gcc`** (and no LLVM RISC-V target or
`lld`). Rather than fail, rv-tune takes the fallback path required by the spec:

* `tools/miniasm.py` is a self-contained RV32IM assembler + ELF32 emitter.
* It assembles the test programs in `programs/*.s` (and the compliance tests)
  into `programs/build/*.elf`, which are **committed** so `ctest` works on a
  clean checkout with zero external toolchain.
* Source attribution uses an `addr,file,line` CSV (`--linemap`) emitted by
  miniasm. The loader also parses DWARF `.debug_line` (v2–v4) when a real
  toolchain is used.

If `riscv64-unknown-elf-gcc` is available you can instead compile
`programs/*.c` with `-march=rv32im -mabi=ilp32`; `programs/matmul.c` and
`programs/matmul_tuned.c` are the reference C sources for the experiment, and
`programs/*.s` are their hand-assembled equivalents.

## Architecture

Each layer is a small, independently tested component:

| layer | files | owns |
|---|---|---|
| memory image | `include/rvtune/memory.h`, `src/memory.cpp` | sparse 4 KiB-page byte memory, little-endian 8/16/32-bit access, alignment faults |
| ELF loading | `include/rvtune/elf_loader.h`, `src/elf_loader.cpp` | ELF32 LE header/program headers/PT_LOAD, `.symtab`/`.strtab`, DWARF `.debug_line`, CSV linemap |
| decode | `include/rvtune/decode.h`, `src/decode.cpp` | RV32IM decoding to `DecodedInsn`, opcode categories |
| functional core | `include/rvtune/cpu.h`, `src/cpu.cpp` | `CpuState` (x0–x31, pc, trap), interpreter, `StepInfo`, deterministic trace formatting |
| timing model | `include/rvtune/timing.h`, `src/timing.cpp` | in-order pipeline, `Cache`, branch predictors, stall attribution, JSON report |
| config | `include/rvtune/config.h`, `src/config.cpp` | JSON timing config (`--config`) |
| JSON | `include/rvtune/json.h`, `src/json.cpp` | dependency-free JSON parser + deterministic writer |
| CLI | `src/main.cpp` | hand-rolled argument parser, run loop, trace/stats/JSON |
| analysis | `tools/miniasm.py`, `hotspots.py`, `blocks.py`, `srcmap.py`, `diff_runs.py`, `bench.py` | assembler, hotspot/block/source/diff/bench tooling |
| UI | `ui/src/*` | React + TypeScript views over the JSON schema |
| verification | `tests/*`, `tests/compliance/*`, `tests/golden/*`, `tests/baselines/*`, `scripts/*` | Catch2 tests, compliance subset, golden traces, timing gate |

## How to run

Configure and build (C++17, CMake ≥ 3.16; Catch2 is fetched automatically):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Assemble the test programs (pure Python, no RISC-V toolchain needed):

```sh
make -C programs
```

Run a program and print the opcode histogram:

```sh
./build/rvtune run programs/build/sum_array.elf --stats
```

Run with the timing model and export JSON:

```sh
mkdir -p out
./build/rvtune run programs/build/matmul.elf --timing --config configs/default.json \
    --linemap programs/build/matmul.linemap.csv --json out/matmul.json
```

Analyse:

```sh
python3 tools/hotspots.py results/matmul_before.json --top 5
python3 tools/blocks.py --trace /tmp/matmul.trace --json results/matmul_before.json
python3 tools/srcmap.py --json results/matmul_before.json --source-root programs
python3 tools/diff_runs.py results/matmul_before.json results/matmul_after.json
```

Regenerate every benchmark and both tuning experiments:

```sh
python3 tools/bench.py
```

Start the UI (bundled sample runs under `ui/public/samples/`):

```sh
cd ui
npm install
npm run dev        # http://localhost:5173
```

Run all tests:

```sh
cmake --build build -j
ctest --test-dir build --output-on-failure
python3 tests/compliance/gen_compliance.py
./scripts/run_golden.sh
python3 scripts/timing_regression.py
python3 -m pytest tools/tests -q
cd ui && npm test -- --run && npm run build
```

## Supported ISA and timing model

**ISA.** Full RV32I + RV32M: `LUI AUIPC JAL JALR`; `BEQ BNE BLT BGE BLTU BGEU`;
`LB LH LW LBU LHU`; `SB SH SW`; `ADDI SLTI SLTIU XORI ORI ANDI SLLI SRLI SRAI`;
`ADD SUB SLL SLT SLTU XOR SRL SRA OR AND`; `FENCE ECALL EBREAK`; `MUL MULH
MULHSU MULHU DIV DIVU REM REMU` (with spec-correct division-by-zero and
`INT_MIN / -1` overflow behaviour). No compressed (C), floating-point (F/D),
atomics (A), or privileged modes. Termination: `ECALL` with `a7=93` halts with
the exit code in `a2`; a store to the `tohost` symbol (riscv-tests convention)
also halts, as does `EBREAK`.

**Timing model** (defaults in `configs/default.json`):

| knob | default |
|---|---|
| issue | 1 instruction/cycle |
| ALU latency | 1 |
| `mul_latency` | 3 |
| `div_latency` | 12 |
| `load_latency` | 2 (hit) |
| `mispredict_penalty` | 3 |
| branch predictor | 2-bit saturating counters, 256 entries (or `always-not-taken`) |
| L1I | 4 KiB, 32-byte lines, 2-way LRU, 10-cycle miss penalty |
| L1D | 4 KiB, 32-byte lines, 2-way LRU, 10-cycle miss penalty |

**Stall-reason taxonomy** — every stall cycle is charged to the PC that caused
it:

* `load_use` — a consumer waits for a load result;
* `muldiv` — a consumer waits for a `MUL*`/`DIV*`/`REM*` result;
* `icache_miss` — instruction-fetch miss;
* `dcache_miss` — load or store miss;
* `branch_mispredict` — conditional branch mispredicted.

## Results

All numbers below were produced by this build. `programs/build/*.elf` are the
committed fixtures; `python3 tools/bench.py` regenerates the JSON.

### Per-program counters (config `configs/default.json`)

| program | retired insns | cycles | CPI | I\$ miss rate | D\$ miss rate | branch mispredict rate |
|---|---:|---:|---:|---:|---:|---:|
| sum_array | 49,179 | 63,587 | 1.293 | 0.0102% | 12.5229% | 0.0244% |
| matmul | 715,100 | 870,637 | 1.2175 | 0.0014% | 7.8647% | 2.9466% |
| matmul_tuned | 750,947 | 835,420 | 1.1125 | 0.0015% | 1.5283% | 2.8675% |
| fib | 229,861 | 284,713 | 1.2386 | 0.0017% | 0.0137% | 49.9977% |
| branchy | 63,529 | 84,098 | 1.3238 | 0.0094% | 12.5229% | 16.6911% |
| strided | 21,019 | 26,919 | 1.2807 | 0.0238% | 13.8909% | 0.0481% |

The `sum_array` retired-instruction count printed by
`./build/rvtune run programs/build/sum_array.elf --stats` is **49,179**.

### Tuning experiment 1 — matmul loop interchange (i-j-k → i-k-j)

| metric | before | after | change |
|---|---:|---:|---:|
| cycles | 870,637 | 835,420 | **−35,217 (−4.04%)** |
| instructions | 715,100 | 750,947 | +35,847 (+5.01%) |
| CPI | 1.2175 | 1.1125 | −8.63% |
| D\$ misses | 5,396 | 1,565 | −71.0% |
| D\$ miss rate | 7.8647% | 1.5283% | **−80.6% relative** |

Measured speedup: **4.04%**. Full walkthrough in
[`docs/tuning_walkthrough.md`](docs/tuning_walkthrough.md).

### Tuning experiment 2 — branch predictor (always-not-taken vs 2-bit)

| metric | always-not-taken | 2-bit | change |
|---|---:|---:|---:|
| cycles | 108,617 | 84,098 | **−24,519 (−22.57%)** |
| mispredicts | 10,224 | 2,051 | −79.94% |
| mispredict rate | 83.2031% | 16.6911% | −66.51 pp |

Measured cycle delta: **−24,519 (−22.57%)**.

### Hotspots — top functions of `matmul` (`tools/hotspots.py`)

```
function                   cycles  %total        insns    CPI dominant stall
-------------------------------------------------------------------------------
matmul                     870617 100.00%       715090  1.217 muldiv
_start                         20   0.00%           10  2.000 icache_miss
```

Because the sample programs are tiny, function attribution yields two rows; the
basic-block view is more informative (`tools/blocks.py`, top 5):

```
block           execs      insns       cycles dominant stall
----------------------------------------------------------------
0x000100a8    32768     589824       729287 muldiv
0x0001009c    33792     101376       101386 branch_mispredict
0x000100f0     1024       9216        22538 dcache_miss
0x0001004c     1024       6144         8734 dcache_miss
0x0001008c     1024       4096         4096 load_use
```

### Verification totals

| suite | result |
|---|---|
| Catch2 unit/regression tests | **57 test cases, 181 assertions**, all passing |
| RV32IM compliance subset | **52/52 tests passing** |
| Golden traces | **6/6 traces match** (full-trace SHA-256 + first 200 lines) |
| Python tooling tests | **9 passing** (`pytest tools/tests`) |
| UI tests | **17 passing** (Vitest + React Testing Library) |
| Timing-regression gate | all counters within 0.5% |

### Simulator throughput

Measured on this machine (Release build) with a 100-million-instruction loop:

```
retired instructions : 100,000,009
best wall time       : 1.776 s   (/usr/bin/time/chrono, best of 3)
throughput           : 56.3 M instructions/s
```

## Limitations and next steps

* No compressed instructions, floating point, atomics, or privileged modes.
* The timing model is a single-issue, in-order, scoreboard-with-blocking-miss
  approximation. It has no branch target buffer, no return-address stack, no
  reorder buffer, no store queue, no TLB, and no multi-level cache hierarchy.
* Cache misses are blocking and charged fully to the accessing instruction;
  prefetching, write-back traffic and MSHRs are not modeled.
* Instruction and data caches are separate and fixed at L1.
* Source attribution for the bundled fixtures uses the miniasm CSV linemap;
  DWARF is parsed for v2–v4 only (v5 falls back to the linemap).
* The compliance subset is hand-generated (one self-checking test per mnemonic),
  not the upstream `riscv-tests` suite, because no toolchain is available here.

Next steps: add a BTB + return-address stack, model a non-blocking L1 with MSHRs,
add an L2, support compressed instructions, and wire DWARF v5 line programs.

## License

MIT — see [`LICENSE`](LICENSE).
