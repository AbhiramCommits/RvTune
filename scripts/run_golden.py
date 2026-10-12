#!/usr/bin/env python3
"""Golden-trace regression.

The instruction trace is the simulator's most sensitive output, so we commit a
hash of the *full* trace for every program (small and cheap) plus the first 200
lines as a human-readable/debuggable artifact.  A mismatch fails the run and
shows a diff of the bounded trace.

Usage:
  scripts/run_golden.sh                 # verify
  scripts/run_golden.sh --update-golden # accept current traces as golden
"""
from __future__ import annotations

import argparse
import difflib
import glob
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GOLDEN = os.path.join(ROOT, "tests", "golden")
SIM = os.path.join(ROOT, "build", "rvtune")
PROGRAMS = os.path.join(ROOT, "programs", "build")
HEAD_LINES = 200


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def main(argv=None) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--update-golden", action="store_true")
    args = ap.parse_args(argv)

    os.makedirs(GOLDEN, exist_ok=True)
    elfs = sorted(glob.glob(os.path.join(PROGRAMS, "*.elf")))
    if not elfs:
        print("run_golden: no ELF fixtures; run `make -C programs`", file=sys.stderr)
        return 2

    failures = 0
    with tempfile.TemporaryDirectory() as tmp:
        for elf in elfs:
            name = os.path.splitext(os.path.basename(elf))[0]
            full = os.path.join(tmp, name + ".full")
            subprocess.run([SIM, "run", elf, "--trace", full],
                           check=True, capture_output=True)
            digest = sha256(full)
            with open(full) as f:
                head = "".join(f.readline() for _ in range(HEAD_LINES))

            sha_path = os.path.join(GOLDEN, name + ".sha256")
            head_path = os.path.join(GOLDEN, name + ".trace")

            if args.update_golden:
                with open(sha_path, "w") as f:
                    f.write(digest + "\n")
                with open(head_path, "w") as f:
                    f.write(head)
                print(f"updated {name}")
                continue

            ok = True
            if not os.path.exists(sha_path) or open(sha_path).read().strip() != digest:
                ok = False
                print(f"FAIL {name}: trace hash mismatch")
            if os.path.exists(head_path):
                expected_head = open(head_path).read()
                if expected_head != head:
                    ok = False
                    diff = difflib.unified_diff(
                        expected_head.splitlines(), head.splitlines(),
                        fromfile=f"golden/{name}.trace", tofile=f"actual/{name}.trace",
                        lineterm="")
                    print("\n".join(list(diff)[:40]))
            if not ok:
                failures += 1

    total = len(elfs)
    if args.update_golden:
        print(f"golden: updated {total} traces")
        return 0
    print(f"golden: {total - failures}/{total} traces match")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
