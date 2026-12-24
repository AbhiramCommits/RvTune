"""Run riscv-tests and riscv-arch-test on rv-tune, with Spike as the reference.

Run it in the validation image: python3 validation/isa_tests.py --sim build-linux/rvtune
"""

from __future__ import annotations

import argparse
import json
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).parent
VENDOR = HERE / "vendor"
WORK = Path("/tmp/isa")
SPIKE = ["spike", "--isa=rv32im_zicsr_zifencei_zicclsm"]  # Zicclsm: unaligned access works
GCC = ["riscv64-unknown-elf-gcc", "-mabi=ilp32", "-static", "-mcmodel=medany", "-nostdlib",
       "-nostartfiles", "-fvisibility=hidden", f"-T{HERE}/env/link.ld"]
MAX = 5_000_000
# The simulator traps on unaligned loads and stores, which the specification allows.
ACCEPTED = {"rv32ui-ma_data"}


def run(command: list, timeout: int = 60) -> subprocess.CompletedProcess:
    command = [str(c) for c in command]
    try:
        return subprocess.run(command, capture_output=True, text=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        return subprocess.CompletedProcess(command, 124, "", "no end")


def failed(done: subprocess.CompletedProcess) -> str:
    lines = (done.stdout + done.stderr).strip().splitlines()
    halted = [line.strip() for line in lines if "halted" in line]
    return f"exit {done.returncode}: {(halted or lines or ['no output'])[-1]}"


def riscv_test(source: Path, sim: Path) -> tuple[str, str | None]:
    """Self-checking: the program reports the number of the check that failed."""
    name = f"{source.parent.name}-{source.stem}"
    elf = WORK / name
    macros = VENDOR / "riscv-tests/isa/macros/scalar"
    built = run([*GCC, "-march=rv32im_zicsr_zifencei", f"-I{HERE}/env", f"-I{macros}", source, "-o", elf])
    if built.returncode:
        return name, "build: " + built.stderr[-300:]
    spike = run([*SPIKE, elf])
    if spike.returncode:
        return name, f"Spike fails too: {failed(spike)}"
    done = run([sim, "run", elf, "--max-insns", MAX])
    return name, None if done.returncode == 0 else failed(done)


def arch_test(source: Path, sim: Path) -> tuple[str, str | None]:
    """The memory that the test leaves behind must equal Spike's, word by word."""
    name = f"{source.parent.parent.name}-{source.stem}"
    elf = WORK / f"arch-{name}"
    suite = VENDOR / "riscv-arch-test"
    built = run([*GCC, "-march=rv32im_zicsr_zifencei", f"-I{suite}/riscof-plugins/rv32/spike_simple/env",
                 f"-I{suite}/riscv-test-suite/env", "-DXLEN=32", "-DFLEN=0", "-DTEST_CASE_1=True",
                 "-Wl,-e,rvtest_entry_point", source, "-o", elf])
    if built.returncode:
        return name, "build: " + built.stderr[-300:]
    want, got = WORK / f"{name}.spike", WORK / f"{name}.rvtune"
    spike = run([*SPIKE, f"+signature={want}", "+signature-granularity=4", elf])
    if spike.returncode or not want.read_text().strip():
        return name, f"Spike fails too: {failed(spike)}"
    done = run([sim, "run", elf, "--max-insns", MAX, "--signature", got])
    if done.returncode:
        return name, failed(done)
    pairs = list(zip(want.read_text().split(), got.read_text().split(), strict=True))
    wrong = [i for i, (a, b) in enumerate(pairs) if a != b]
    if wrong:
        i = wrong[0]
        return name, f"{len(wrong)} of {len(pairs)} words differ, first {i}: {pairs[i]}"
    return name, None


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--sim", type=Path, required=True)
    ap.add_argument("--out", type=Path, default=Path("results/isa_tests.json"))
    args = ap.parse_args()
    WORK.mkdir(exist_ok=True)
    isa, arch = VENDOR / "riscv-tests/isa", VENDOR / "riscv-arch-test/riscv-test-suite/rv32i_m"
    suites = {
        "riscv-tests": (riscv_test, [*isa.glob("rv32ui/*.S"), *isa.glob("rv32um/*.S")]),
        "riscv-arch-test": (arch_test, [p for x in ("I", "M", "Zifencei") for p in arch.glob(f"{x}/src/*.S")]),
    }
    report, bad = {}, 0
    for suite, (check, sources) in suites.items():
        with ThreadPoolExecutor() as pool:
            results = dict(pool.map(lambda s: check(s, args.sim), sorted(sources)))
        failures = {name: why for name, why in results.items() if why}
        bad += len(failures.keys() - ACCEPTED)
        report[suite] = {"passed": len(results) - len(failures), "total": len(results),
                         "failures": failures, "tests": sorted(results)}
        print(f"{suite}: {len(results) - len(failures)}/{len(results)}")
        for name, why in failures.items():
            print(f"  {name}: {why}")
    args.out.write_text(json.dumps(report, indent=1) + "\n")
    raise SystemExit(bool(bad))


if __name__ == "__main__":
    main()
