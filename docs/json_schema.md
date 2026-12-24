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
    "branches": 35906,
    "cpi": 1.27134,
    "cycles": 862142,
    "dcache": {
      "accesses": 68610,
      "load_misses": 3479,
      "loads": 65537,
      "miss_rate": 0.0693776,
      "misses": 4760,
      "store_misses": 1281,
      "stores": 3073
    },
    "icache": {
      "accesses": 678134,
      "miss_rate": 1.17971e-05,
      "misses": 8
    },
    "instructions": 678134,
    "ipc": 0.786569,
    "mispredict_rate": 0.0294658,
    "mispredicts": 1058,
    "stall_total": 184008,
    "stalls": {
      "branch_mispredict": 3174,
      "dcache_miss": 47600,
      "icache_miss": 80,
      "load_use": 32768,
      "memory_busy": 0,
      "muldiv": 65536,
      "redirect": 34850
    }
  },

  // One row per function symbol that executed, sorted by cycles descending.
  "functions": [
    {
      "name": "matmul",
      "start": "0x00010020",
      "cycles": 862113,
      "instructions": 678126,
      "cpi": 1.271,
      "dominant_stall": "muldiv",
      "stalls": { /* same shape as above */ }
    }
  ],

  // One row per basic block start, sorted by cycles descending.
  "basic_blocks": [
    {
      "pc": "0x0001007c",
      "cycles": 722938,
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
* The stall reasons are disjoint and sum to `stall_total`. Every stall
  cycle is attributed to the PC that *caused* it (the producer of a load-use or
  mul/div hazard, the fetching PC of a cache miss, the branch PC of a
  mispredict or a taken branch). `redirect` is the cost of a jump or a correctly predicted taken branch.
  `memory_busy` appears only when `memory_blocks` is set. Consequently the per-function stall breakdown can differ from the
  per-function self-cycle total.
* `stores`/`store_misses` and `loads`/`load_misses` partition `dcache.accesses`
  and `dcache.misses`.
* `functions[].start` and `basic_blocks[].pc` are `0x`-prefixed 8-digit hex
  strings so the JSON stays human-readable.
* `source_lines` is omitted (not empty) when no line information is available.
* Output is serialized with sorted object keys, two-space indentation and
  newline termination, so diffs are stable except for `metadata.timestamp`.
