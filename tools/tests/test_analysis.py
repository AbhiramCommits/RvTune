import diff_runs
import hotspots
import blocks


def _report(cycles, instructions, dcache_misses=0, functions=None):
    return {
        "aggregate": {
            "cycles": cycles,
            "instructions": instructions,
            "cpi": cycles / instructions if instructions else 0,
            "ipc": instructions / cycles if cycles else 0,
            "stalls": {"load_use": 0, "muldiv": 0, "icache_miss": 0,
                       "dcache_miss": dcache_misses, "branch_mispredict": 0},
            "stall_total": dcache_misses,
            "branches": 10,
            "mispredicts": 1,
            "mispredict_rate": 0.1,
            "icache": {"accesses": 100, "misses": 1, "miss_rate": 0.01},
            "dcache": {"accesses": 100, "misses": dcache_misses,
                       "miss_rate": dcache_misses / 100},
        },
        "functions": functions or [],
        "basic_blocks": [],
    }


def test_pct_change():
    assert diff_runs.pct_change(100, 90) == -10
    assert diff_runs.pct_change(0, 0) == 0


def test_diff_reports_speedup():
    before = _report(1000, 800)
    after = _report(900, 800)
    counters, functions = diff_runs.build_diff(before, after)
    cycles = next(c for c in counters if c["counter"] == "cycles")
    assert cycles["delta"] == -100
    assert cycles["pct_change"] == -10


def test_diff_threshold_exit_code(tmp_path, capsys):
    import json
    b = tmp_path / "b.json"
    a = tmp_path / "a.json"
    b.write_text(json.dumps(_report(1000, 800)))
    a.write_text(json.dumps(_report(1100, 800)))
    rc = diff_runs.main([str(b), str(a), "--threshold-pct", "5"])
    assert rc == 1  # 10% regression exceeds 5%


def test_hotspot_sorting_by_cycles_and_stalls():
    functions = [
        {"name": "a", "start": "0x0", "cycles": 100, "instructions": 50, "cpi": 2.0,
         "dominant_stall": "load_use",
         "stalls": {"load_use": 1, "muldiv": 0, "icache_miss": 0, "dcache_miss": 0,
                    "branch_mispredict": 0}},
        {"name": "b", "start": "0x0", "cycles": 400, "instructions": 50, "cpi": 8.0,
         "dominant_stall": "dcache_miss",
         "stalls": {"load_use": 0, "muldiv": 0, "icache_miss": 0, "dcache_miss": 90,
                    "branch_mispredict": 0}},
    ]
    report = _report(500, 100, functions=functions)
    rows = hotspots.rows_from_report(report)
    by_cycles = hotspots.sort_rows(rows, "cycles")
    assert by_cycles[0]["name"] == "b"
    assert hotspots.sort_rows(rows, "stalls")[0]["name"] == "b"


def test_blocks_reconstruct_counts_entry_and_targets():
    # entry 0x100: beq (not taken fallthrough), addi, jal, addi
    trace = "\n".join([
        "0 00000100 00000063 beq ... | -",
        "1 00000104 00108093 addi ... | x1:1",
        "2 00000108 0080006f jal ... | x0:0",
        "3 00000110 00108093 addi ... | x1:2",
    ])
    import tempfile
    import os
    fd, path = tempfile.mkstemp()
    os.write(fd, trace.encode())
    os.close(fd)
    try:
        entries = blocks.parse_trace(path)
        result = blocks.reconstruct(entries)
    finally:
        os.unlink(path)
    starts = [b["start"] for b in result]
    assert starts[0] == 0x100            # entry is a leader
    assert 0x110 in starts               # jal target is a leader
    total_instructions = sum(b["instructions"] for b in result)
    assert total_instructions == 4
