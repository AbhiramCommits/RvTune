# Tuning walkthrough

Two experiments. `python3 tools/bench.py` repeats them and writes the reports to `results/`.

## 1. Swapping two loops of a matrix multiplication

`programs/matmul.s` multiplies two 32×32 integer matrices in `i-j-k` order. Its innermost loop goes down
a column of `B`, 128 bytes at a time, so almost every access to `B` is in another cache line.
`programs/matmul_tuned.s` uses `i-k-j` order: the innermost loop goes along a row of `B` and of `C`.

```sh
python3 tools/diff_runs.py results/matmul_before.json results/matmul_after.json
```

| Default configuration | `i-j-k` | `i-k-j` | Change |
|---|---|---|---|
| Cycles | 862,142 | 835,260 | −3.1% |
| Instructions | 678,134 | 715,003 | +5.4% |
| CPI | 1.271 | 1.168 | −8.1% |
| Data-cache misses | 4,760 | 1,557 | −67.3% |
| Stall cycles | 184,008 | 120,257 | −34.6% |

The gain is small because a 4 KiB data cache still holds one column's lines (32 lines of 32 bytes) from
one pass to the next. The same two programs in C, compiled by GCC with `-O2`, show what happens when it
cannot (`results/benchmarks.json`):

| Data cache | `i-j-k` CPI | `i-k-j` CPI | Cycles saved |
|---|---|---|---|
| 4 KiB | 1.64 | 1.31 | 5% |
| 2 KiB | 2.81 | 1.43 | 40% |

## 2. Branch prediction

`programs/branchy.s` fills an array with pseudo-random numbers and branches on each of them.

```sh
python3 tools/diff_runs.py results/branchy_notaken.json results/branchy_2bit.json
```

| | Always "not taken" | 2-bit counters | Change |
|---|---|---|---|
| Cycles | 108,601 | 93,278 | −14.1% |
| Mispredictions | 10,224 | 2,051 | −79.9% |
| Misprediction stalls | 30,672 | 6,153 | −79.9% |
| Taken-branch stalls | 2 | 9,198 | |

The predictor learns the loops' backward branches but not the random one. A correctly predicted taken
branch still costs one cycle, because the model has no branch target buffer.

## In the UI

`ui/public/samples/` holds these four reports. In the **Compare** tab, choose one as *before* and the
other as *after* to see the change in cycles, in every counter and in every function.
