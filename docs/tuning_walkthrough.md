# Tuning walkthrough: making `matmul` cache-friendly

This walks through the two tuning experiments that ship with rv-tune, using the
exact numbers produced by the build in this repository. Everything here is
reproducible with `python3 tools/bench.py`.

## Experiment 1 — loop interchange on `matmul`

`matmul` multiplies two 32×32 `int` matrices held in row-major `.bss`. The
"before" version uses the classic `i-j-k` order:

```c
for (i) for (j) { sum = 0; for (k) sum += A[i*N+k] * B[k*N+j]; C[i*N+j] = sum; }
```

The inner `k` loop walks `B` *column-wise*: consecutive accesses are `N` ints
(128 bytes) apart, so nearly every `B` reference lands on a different cache
line. With the default L1D (4 KiB, 32-byte lines, 2-way, 10-cycle miss
penalty) that shows up as a miss-dominated run.

The "after" version (`matmul_tuned`) interchanges the two inner loops to `i-k-j`:

```c
for (i) { for (j) C[i*N+j] = 0;
          for (k) { aik = A[i*N+k]; for (j) C[i*N+j] += aik * B[k*N+j]; } }
```

Now both `B[k][*]` and `C[i][*]` are walked contiguously and `A[i][k]` is
loop-invariant, so the working set per inner loop is one row of `B` and one row
of `C`.

Run both under the same config and diff:

```sh
./build/rvtune run programs/build/matmul.elf       --timing --config configs/default.json \
    --linemap programs/build/matmul.linemap.csv        --json results/matmul_before.json
./build/rvtune run programs/build/matmul_tuned.elf --timing --config configs/default.json \
    --linemap programs/build/matmul_tuned.linemap.csv  --json results/matmul_after.json
python3 tools/diff_runs.py results/matmul_before.json results/matmul_after.json
```

Measured result (default config):

| metric | before (i-j-k) | after (i-k-j) | change |
|---|---:|---:|---:|
| cycles | 870,637 | 835,420 | **−35,217 (−4.04%)** |
| instructions | 715,100 | 750,947 | +35,847 (+5.01%) |
| CPI | 1.2175 | 1.1125 | −0.1050 (−8.63%) |
| D\$ misses | 5,396 | 1,565 | −3,831 (−71.0%) |
| D\$ miss rate | 7.8647% | 1.5283% | **−80.6% relative** |
| stall cycles (total) | 155,537 | 84,473 | −71,064 (−45.7%) |

The reordered loop executes ~5% *more* instructions (an extra pass to zero `C`
and a load/store pair in the innermost loop) yet retires ~4% faster, because the
D-cache stall cycles fall by 38,310. The speedup is real but modest: the model
charges a 10-cycle miss penalty and the miss count is only ~5,400, so halving
the instructions that miss cannot dominate a 715k-instruction run.

## Experiment 2 — branch predictor: always-not-taken vs 2-bit

`branchy` fills a 4096-element array with an LCG and scans it, branching on a
near-50%-taken data-dependent condition. Both loops use a *taken* back-edge, so
an always-not-taken predictor mispredicts every back-edge while a 2-bit
saturating-counter predictor learns them.

```sh
./build/rvtune run programs/build/branchy.elf --timing --config configs/notaken.json \
    --json results/branchy_notaken.json
./build/rvtune run programs/build/branchy.elf --timing --config configs/2bit.json \
    --json results/branchy_2bit.json
python3 tools/diff_runs.py results/branchy_notaken.json results/branchy_2bit.json
```

Measured result:

| metric | always-not-taken | 2-bit | change |
|---|---:|---:|---:|
| cycles | 108,617 | 84,098 | **−24,519 (−22.57%)** |
| mispredicts | 10,224 | 2,051 | −8,173 (−79.94%) |
| mispredict rate | 83.20% | 16.69% | −66.51 pp |
| mispredict stall cycles | 30,672 | 6,153 | −24,519 (−79.94%) |

The 2-bit predictor removes ~8,173 mispredictions; at a 3-cycle penalty that is
exactly the 24,519-cycle difference.

## The compare view in the UI

`ui/public/samples/` bundles `matmul_before.json` / `matmul_after.json` and
`branchy_notaken.json` / `branchy_2bit.json`. Open the **Compare** tab, choose
`matmul_before.elf` as *before* and `matmul_after.elf` as *after*, and the app
shows:

* a headline **Cycle speedup: 4.04%**;
* a counter table with before/after/delta/% change rows for cycles,
  instructions, CPI, stall total, I\$/D\$ misses and each stall reason;
* a per-function list where `matmul` is tagged `improved` (cycles drop
  870,617 → 835,420) and `_start` is `unchanged`.

Switching *before* to `branchy_notaken` and *after* to `branchy_2bit` shows the
**22.57%** cycle speedup and the mispredict-rate drop from 0.8320 to 0.1669,
matching `tools/diff_runs.py` exactly (both use the same diff maths).
