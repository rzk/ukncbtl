#!/usr/bin/env python3
"""Check C++ file length and optionally lint the configured translation units."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import subprocess


ROOT = Path(__file__).resolve().parents[2]
SOURCE_DIRS = ("emulator", "tests", "benchmarks")
SOURCE_EXTENSIONS = {".cc", ".cpp", ".cxx", ".cppm", ".ixx"}
CPP_EXTENSIONS = SOURCE_EXTENSIONS | {".h", ".hh", ".hpp", ".hxx", ".ipp", ".inl"}
LINE_LIMIT = 1000
CHECKS = ",".join((
    "-*",
    "clang-analyzer-core.*",
    "bugprone-dangling-handle",
    "bugprone-suspicious-semicolon",
    "bugprone-use-after-move",
    "modernize-use-nullptr",
))


def project_files():
    output = subprocess.check_output(
        ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--", *SOURCE_DIRS],
        cwd=ROOT,
    )
    paths = {ROOT / Path(name.decode()) for name in output.split(b"\0") if name}
    return sorted(path for path in paths if path.suffix in CPP_EXTENSIONS and path.is_file())


def check_lengths(files):
    passed = True
    for path in files:
        with path.open("rb") as source:
            lines = sum(1 for _ in source)
        if lines > LINE_LIMIT:
            print(f"{path.relative_to(ROOT)} has {lines} lines (limit {LINE_LIMIT})")
            passed = False
    return passed


def check_tidy(files, build_dir, executable, jobs):
    database_path = build_dir / "compile_commands.json"
    database = json.loads(database_path.read_text(encoding="utf-8"))
    compiled = {(Path(entry["directory"]) / entry["file"]).resolve() for entry in database}
    units = [path for path in files if path.suffix in SOURCE_EXTENSIONS and path in compiled]
    if not units:
        print(f"{database_path} contains no project C++ translation units")
        return False

    header_filter = f"^{re.escape(ROOT.as_posix())}/({'|'.join(SOURCE_DIRS)})/"
    command = [executable, "-p", str(build_dir), "--quiet", f"--checks={CHECKS}",
               f"--header-filter={header_filter}"]

    def lint(path):
        return subprocess.run([*command, str(path)], cwd=ROOT, capture_output=True, text=True)

    passed = True
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        for path, result in zip(units, pool.map(lint, units)):
            if result.returncode:
                print(f"clang-tidy failed for {path.relative_to(ROOT)}")
                print(result.stdout + result.stderr, end="")
                passed = False
    if passed:
        print(f"clang-tidy passed for {len(units)} translation units")
    return passed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, help="Check compile_commands.json in this build directory")
    parser.add_argument("--clang-tidy", default="clang-tidy")
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")

    files = project_files()
    if not check_lengths(files):
        return 1
    print(f"Checked the {LINE_LIMIT}-line limit for {len(files)} C++ files")
    if args.build_dir and not check_tidy(files, args.build_dir.resolve(), args.clang_tidy, args.jobs):
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
