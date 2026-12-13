"""Run all native tests in a fresh build directory and report firmware coverage."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parents[1]


def counts(source, build):
    relative = source.relative_to(ROOT)
    notes = (build / "native" / relative).with_suffix(".gcno")
    if not notes.is_file() or not notes.with_suffix(".gcda").is_file():
        raise SystemExit(f"Missing test coverage data for {relative}")
    raw = subprocess.check_output(
        ["gcov", "--stdout", "--json-format", "--branch-probabilities", str(notes)],
        cwd=ROOT,
    )
    for entry in json.loads(raw)["files"]:
        if Path(entry["file"]).resolve() == source:
            lines = entry["lines"]
            branches = [b for line in lines for b in line["branches"]]
            functions = entry["functions"]
            return (
                sum(f["execution_count"] > 0 for f in functions), len(functions),
                sum(line["count"] > 0 for line in lines), len(lines),
                sum(b["count"] > 0 for b in branches), len(branches),
            )
    raise SystemExit(f"gcov did not report {relative}")


def ratio(hit, total):
    return f"{hit}/{total} ({hit / total:.1%})" if total else "n/a"


def main():
    pio = shutil.which("pio")
    command = [pio] if pio else [sys.executable, "-m", "platformio"]
    if not shutil.which("gcov"):
        raise SystemExit("Add the GCC toolchain containing gcov to PATH.")
    (ROOT / ".pio").mkdir(exist_ok=True)
    with TemporaryDirectory(prefix="coverage-", dir=ROOT / ".pio") as folder:
        subprocess.run(
            command + ["test", "-e", "native"],
            cwd=ROOT,
            env=dict(os.environ, PLATFORMIO_BUILD_DIR=folder, SMARTFAN_COVERAGE="1"),
            check=True,
        )
        rows = {
            source.relative_to(ROOT).as_posix(): counts(source, Path(folder))
            for source in sorted((ROOT / "src").rglob("*.c"))
        }
        rows["Total"] = tuple(map(sum, zip(*rows.values())))
        print(f"{'Firmware':26} {'Functions called':20} {'Lines executed':20} Branches taken")
        for name, (calls, funcs, hit, total, taken, branches) in rows.items():
            print(f"{name:26} {ratio(calls, funcs):20} {ratio(hit, total):20} {ratio(taken, branches)}")


if __name__ == "__main__":
    main()
