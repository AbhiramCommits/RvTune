"""Build CoreMark and Embench once and run the same files on Spike, Ibex and rv-tune.

Also counts cycles for the official instruction tests and sweeps the caches and the predictor.

Spike must execute the same instructions in the same order; Ibex gives the true cycle counts.
Run it in the validation image after fetch.sh and build_ibex.sh.
"""

from __future__ import annotations

import argparse
import copy
import csv
import json
import re
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).parent.resolve()
VENDOR, PORT = HERE / "vendor", HERE / "port"
BUILD = Path("/tmp/bench")
CFLAGS = ["-O2", "-march=rv32im", "-mabi=ilp32", "-ffunction-sections", "-fdata-sections", "-w"]
LINK = ["-nostartfiles", f"-T{PORT}/link.ld", "-Wl,--gc-sections", "-Wl,--no-warn-rwx-segments"]
LIMIT = 30_000_000  # cycles; every program ends long before
MEMORY = "-m0x20000:0x1000,0x100000:0x100000"
CORES = {"small": "ibex-small", "maxperf": "ibex-maxperf"}


def sh(command: list, **more) -> subprocess.CompletedProcess:
    return subprocess.run([str(c) for c in command], capture_output=True, text=True, **more)


def build(name: str, sources: list[Path], flags: list[str]) -> Path:
    elf = BUILD / f"{name}.elf"
    done = sh(["riscv64-unknown-elf-gcc", "--specs=picolibc.specs", *CFLAGS, *LINK, *flags,
               PORT / "crt0.S", *sources, "-lm", "-o", elf])
    if done.returncode:
        raise SystemExit(f"{name}: {done.stderr[-1500:]}")
    return elf


def build_all() -> dict[str, Path]:
    BUILD.mkdir(exist_ok=True)
    coremark, embench = VENDOR / "coremark", VENDOR / "embench-iot"
    jobs = {
        "coremark": (
            [*sorted(coremark.glob("core_*.c")), PORT / "coremark/core_portme.c"],
            [f"-I{coremark}", f"-I{PORT}/coremark", "-DITERATIONS=10", "-DPERFORMANCE_RUN=1",
             "-Dmain=coremark_main"],
        )
    }
    support = [embench / "support/main.c", embench / "support/beebsc.c", PORT / "embench.c"]
    for folder in sorted((embench / "src").iterdir()):
        if folder.is_dir():
            flags = [f"-I{embench}/support", f"-I{folder}", "-DGLOBAL_SCALE_FACTOR=1", "-DWARMUP_HEAT=0"]
            jobs[folder.name] = ([*sorted(folder.glob("*.c")), *support], flags)
    for name in ("matmul", "matmul_tuned"):  # this repository's own C programs
        jobs[name] = ([HERE.parent / f"programs/{name}.c"], [])
    with ThreadPoolExecutor() as pool:
        return dict(zip(jobs, pool.map(lambda n: build(n, *jobs[n]), jobs), strict=True))


def build_isa_tests() -> dict[str, Path]:
    """riscv-tests in Ibex's memory map. Left out: ma_data (traps) and fence_i."""
    isa, elves = VENDOR / "riscv-tests/isa", {}
    for source in sorted([*isa.glob("rv32ui/*.S"), *isa.glob("rv32um/*.S")]):
        if source.stem in ("ma_data", "fence_i"):
            continue
        elf = elves[source.stem] = BUILD / f"isa-{source.stem}.elf"
        done = sh(["riscv64-unknown-elf-gcc", "-DIBEX", "-march=rv32im_zicsr_zifencei", "-mabi=ilp32",
                   "-static", "-mcmodel=medany", "-nostdlib", "-nostartfiles", "-Wl,-N",
                   f"-T{HERE}/env/link_ibex.ld", f"-I{HERE}/env", f"-I{isa}/macros/scalar",
                   source, "-o", elf])
        if done.returncode:
            raise SystemExit(f"{source.stem}: {done.stderr[-1500:]}")
    return elves


def variants(default: dict) -> dict[str, dict]:
    """One setting changed at a time, from the default configuration."""
    out = {}
    for cache in ("icache", "dcache"):
        for size in (512, 1024, 2048, 4096, 8192, 16384):
            out[f"{cache}-{size}"] = config = copy.deepcopy(default)
            config["pipeline"][cache]["size"] = size
    for entries in (0, 16, 64, 256, 1024, 4096):
        out[f"predictor-{entries}"] = config = copy.deepcopy(default)
        kind = "2bit" if entries else "always-not-taken"
        config["pipeline"]["branch_predictor"] = {"type": kind, "entries": entries or 1}
    return out


def sweep(sim: Path, elves: dict[str, Path], default: dict) -> dict:
    files = {}
    for name, config in variants(default).items():
        files[name] = BUILD / f"{name}.json"
        files[name].write_text(json.dumps(config))
    jobs = [(program, setting) for program in elves for setting in files]
    with ThreadPoolExecutor(6) as pool:
        runs = list(pool.map(lambda job: rvtune(sim, elves[job[0]], files[job[1]]), jobs))
    out: dict = {program: {} for program in elves}
    for (program, setting), run in zip(jobs, runs, strict=True):
        out[program][setting] = {
            "cpi": round(run["cycles"] / run["instructions"], 4),
            "icache_miss_rate": round(run["icache"]["miss_rate"], 5),
            "dcache_miss_rate": round(run["dcache"]["miss_rate"], 5),
            "mispredict_rate": round(run["mispredict_rate"], 5),
            "stalls_per_instruction": {
                k: round(v / run["instructions"], 4) for k, v in run["stalls"].items() if v
            },
        }
    return out


def rvtune(sim: Path, elf: Path, config: Path) -> dict:
    out = elf.with_suffix(f".{config.stem}.json")
    done = sh([sim, "run", elf, "--timing", "--config", config, "--json", out, "--max-insns", LIMIT])
    if done.returncode:
        raise SystemExit(f"{elf.stem} on rv-tune: {done.stdout[-400:]}{done.stderr[-400:]}")
    return json.loads(out.read_text())["aggregate"]


def ibex(core: str, elf: Path) -> dict:
    with tempfile.TemporaryDirectory() as folder:
        sim = VENDOR / f"ibex/build-{core}/Vibex_simple_system"
        done = sh([sim, f"--meminit=ram,{elf}", "+ibex_tracer_enable=0", f"--term-after-cycles={LIMIT}"], cwd=folder)
        table = Path(folder) / "ibex_simple_system_pcount.csv"
        if done.returncode or not table.exists():
            raise SystemExit(f"{elf.stem} on Ibex: {done.stdout[-800:]}")
        rows = {row[0].strip(): int(row[1]) for row in csv.reader(table.open()) if len(row) > 1}
    return rows


def same_path(sim: Path, elf: Path, instructions: int) -> bool:
    """Compare the address and the machine word of every instruction with Spike's log."""
    line = re.compile(r"core\s+0: 0x([0-9a-f]+) \(0x([0-9a-f]+)\)")
    spike = subprocess.Popen(["spike", "-l", "--isa=rv32im", MEMORY, str(elf)],
                             stderr=subprocess.PIPE, stdout=subprocess.DEVNULL, text=True)
    fifo = elf.with_suffix(".trace")
    fifo.unlink(missing_ok=True)
    subprocess.run(["mkfifo", fifo], check=True)
    ours = subprocess.Popen([sim, "run", elf, "--trace", fifo], stdout=subprocess.DEVNULL)
    seen = 0
    with fifo.open() as trace:
        for text in spike.stderr:
            found = line.match(text)
            if not found or int(found[1], 16) < 0x100000:
                continue  # Spike's own boot code
            _, pc, word, *_ = trace.readline().split(maxsplit=3)
            if (int(pc, 16), int(word, 16)) != (int(found[1], 16) & 0xFFFFFFFF, int(found[2], 16)):
                print(f"{elf.stem}: instruction {seen} differs: {pc} {word}, Spike {text.strip()}")
                break
            seen += 1
            if seen == instructions:
                break
    spike.kill()
    ours.kill()
    return seen == instructions


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--sim", type=Path, required=True)
    ap.add_argument("--only", nargs="*")
    ap.add_argument("--skip-spike", action="store_true")
    ap.add_argument("--out", type=Path, default=Path("results/benchmarks.json"))
    args = ap.parse_args()
    args.sim = args.sim.resolve()
    elves = {n: e for n, e in build_all().items() if not args.only or n in args.only}
    tests = {} if args.only else build_isa_tests()
    configs = HERE.parent / "configs"

    def measure(name: str) -> dict:
        elf, row = elves[name], {}
        for core, config in CORES.items():
            truth, ours = ibex(core, elf), rvtune(args.sim, elf, configs / f"{config}.json")
            row[core] = {
                "ibex_cycles": truth["Cycles"],
                "ibex_instructions": truth["Instructions Retired"],
                "rvtune_cycles": ours["cycles"],
                "error_pct": round((ours["cycles"] / truth["Cycles"] - 1) * 100, 2),
                "ibex_counters": truth,
                "rvtune_stalls": ours["stalls"],
            }
        row["instructions"] = ours["instructions"]
        if not args.skip_spike:
            row["same_instructions_as_spike"] = same_path(args.sim, elf, ours["instructions"])
        return row

    with ThreadPoolExecutor(6) as pool:
        report = dict(zip(elves, pool.map(measure, elves), strict=True))
    for name, row in report.items():
        print(f"{name:16}{row['instructions']:>10}  spike {row.get('same_instructions_as_spike')}  "
              + "  ".join(f"{c}: Ibex {row[c]['ibex_cycles']} rv-tune {row[c]['rvtune_cycles']} "
                          f"({row[c]['error_pct']:+.1f}%)" for c in CORES))
    for core in CORES:
        errors = [abs(row[core]["error_pct"]) for row in report.values()]
        print(f"{core}: mean error {sum(errors) / len(errors):.2f}%, largest {max(errors):.2f}%")
    def gap(job: tuple[str, str]) -> int:
        elf, config = tests[job[0]], configs / f"{CORES[job[1]]}.json"
        return ibex(job[1], elf)["Cycles"] - rvtune(args.sim, elf, config)["cycles"]

    jobs = [(test, core) for test in tests for core in CORES]
    with ThreadPoolExecutor(6) as pool:
        gaps = dict(zip((f"{t}/{c}" for t, c in jobs), pool.map(gap, jobs), strict=True))
    print(f"instruction tests: {len(tests)}, Ibex cycles minus rv-tune cycles: {sorted(set(gaps.values()))}")
    worst = [abs(row[c]["ibex_cycles"] - row[c]["rvtune_cycles"]) for row in report.values() for c in CORES]
    if any(g != 5 for g in gaps.values()) or max(worst) > 5 or not all(
        row.get("same_instructions_as_spike", True) for row in report.values()
    ):
        raise SystemExit("The simulator no longer agrees with Ibex or Spike")
    default = json.loads((configs / "default.json").read_text())
    settings = sweep(args.sim, elves, default)
    args.out.write_text(json.dumps({"benchmarks": report, "isa_test_cycle_gap": gaps,
                                    "sweep": settings}, indent=1) + "\n")


if __name__ == "__main__":
    main()
