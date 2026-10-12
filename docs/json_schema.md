# rvtune JSON export schema (version 1)

`rvtune run <elf> --timing --json out.json` writes a single JSON object. The
top-level `schema_version` is the contract; consumers (Python tools, React UI)
should check it before reading anything else.

```jsonc
{
  "schema_version": 1,

  "metadata": {
    "tool": "rvtune",
    "tool_version": "rvtune 0.1.0",
    "elf": "programs/build/matmul.elf", // path passed on the command line
    "config": "configs/default.json",   // or "<defaults>"
    "timestamp": "2026-01-01T00:00:00Z",// UTC, generation time
    "entry": "0x00010000",              // entry PC, hex string
    "halt": "exit",                     // trap name that stopped the CPU
    "exit_code": 0
  },

  // Echo of the effective timing configuration.
  "config": { "schema_version": 1, "pipeline": { /* ... */ } },

  "aggregate": {
    "cycles": 870637,
    "instructions": 715100,
    "cpi": 1.2175,
    "ipc": 0.8214,
    "stalls": {
      "load_use": 32767,
      "muldiv": 65536,
      "icache_miss": 100,
      "dcache_miss": 53960,
      "branch_mispredict": 3174
    },
    "stall_total": 155537,
    "branches": 35906,
    "mispredicts": 1058,
    "mispredict_rate": 0.029466,
    "icache": { "accesses": 715100, "misses": 10, "miss_rate": 0.000014 },
    "dcache": {
      "accesses": 68610,
      "misses": 5396,
      "miss_rate": 0.078647,
      "loads": 65537,
      "stores": 3073,
      "load_misses": 4114,
      "store_misses": 1282
    }
  },

  // One row per function symbol that executed, sorted by cycles descending.
  "functions": [
    {
      "name": "matmul",
      "start": "0x00010028",
      "cycles": 870617,
      "instructions": 715090,
      "cpi": 1.217,
      "dominant_stall": "muldiv",
      "stalls": { "load_use": 32767, "muldiv": 65536, /* ... */ }
    }
  ],

  // One row per basic block start, sorted by cycles descending.
  "basic_blocks": [
    {
      "pc": "0x000100a8",
      "cycles": 729287,
      "instructions": 589824,
      "executions": 32768,
      "dominant_stall": "muldiv",
      "stalls": { /* same shape as above */ }
    }
  ],

  // Present only when a line map is available (DWARF .debug_line or --linemap).
  "source_lines": [
    { "file": "matmul.s", "line": 54, "cycles": 65536, "instructions": 65536 }
  ]
}
```

## Field notes

* `cycles` is the pipeline-modeled cycle count; `instructions` is the number of
  retired instructions. `cpi = cycles / instructions`, `ipc = 1 / cpi`.
* The five stall reasons are disjoint and sum to `stall_total`. Every stall
  cycle is attributed to the PC that *caused* it (the producer of a load-use or
  mul/div hazard, the fetching PC of a cache miss, the branch PC of a
  mispredict). Consequently the per-function stall breakdown can differ from the
  per-function self-cycle total.
* `stores`/`store_misses` and `loads`/`load_misses` partition `dcache.accesses`
  and `dcache.misses`.
* `functions[].start` and `basic_blocks[].pc` are `0x`-prefixed 8-digit hex
  strings so the JSON stays human-readable.
* `source_lines` is omitted (not empty) when no line information is available.
* Output is serialized with sorted object keys, two-space indentation and
  newline termination, so diffs are stable except for `metadata.timestamp`.
