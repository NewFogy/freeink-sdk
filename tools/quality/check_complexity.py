#!/usr/bin/env python3
"""Fail when a changed C or C++ function is too complex, long, or wide.

Limits apply to functions in files a change touches, so upstream code we do not
modify never blocks a build. Generated font data and third-party code are skipped.

Usage:
  check_complexity.py --base <rev>        files changed in <rev>...HEAD
  check_complexity.py --staged            files staged in the index
  check_complexity.py --files a.cpp b.h   explicit files
"""

import argparse
import subprocess
import sys
from pathlib import Path

MAX_CYCLOMATIC = 15
MAX_FUNCTION_LINES = 100
MAX_PARAMETERS = 7

SOURCE_SUFFIXES = (".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".inl")
SKIP_PARTS = (
    "builtinFonts/",
    "lib/I18n/translations/",
    "lib/MiniBidi/",
    "lib/OtShaper/generated/",
    "third_party/",
    "/.pio/",
    "/build/",
)


def run_git(args, cwd):
    result = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True, check=False)
    if result.returncode != 0:
        raise RuntimeError(f"git {' '.join(args)} failed: {result.stderr.strip()}")
    return result.stdout


def wanted(path):
    return path.endswith(SOURCE_SUFFIXES) and not any(part in "/" + path for part in SKIP_PARTS)


def changed_files(args):
    if args.files:
        return [f for f in args.files if wanted(f)]
    if args.staged:
        names = run_git(["diff", "--cached", "--name-only", "--diff-filter=ACMR", "-z"], args.repo)
    else:
        names = run_git(["diff", "--name-only", "--diff-filter=ACMR", "-z", f"{args.base}...HEAD"], args.repo)
    return [n for n in names.split("\0") if n and wanted(n)]


def analyse(paths, repo):
    """Run lizard and return the offending functions as readable strings."""
    existing = [p for p in paths if (Path(repo) / p).is_file()]
    if not existing:
        return []
    command = [
        sys.executable,
        "-m",
        "lizard",
        "-C",
        str(MAX_CYCLOMATIC),
        "-L",
        str(MAX_FUNCTION_LINES),
        "-a",
        str(MAX_PARAMETERS),
        "-w",
        *existing,
    ]
    result = subprocess.run(command, cwd=repo, capture_output=True, text=True, check=False)
    if result.returncode not in (0, 1):
        raise RuntimeError(f"lizard failed: {result.stderr.strip() or result.stdout.strip()}")
    return [line for line in result.stdout.splitlines() if "warning:" in line]


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--base")
    mode.add_argument("--staged", action="store_true")
    mode.add_argument("--files", nargs="+")
    parser.add_argument("--repo", default=".")
    args = parser.parse_args(argv[1:])

    try:
        paths = changed_files(args)
        offenders = analyse(paths, args.repo)
    except RuntimeError as error:
        print(error, file=sys.stderr)
        return 2

    for line in offenders:
        print(line, file=sys.stderr)
    if offenders:
        print(
            f"complexity: {len(offenders)} function(s) exceed CCN {MAX_CYCLOMATIC}, "
            f"{MAX_FUNCTION_LINES} lines, or {MAX_PARAMETERS} parameters",
            file=sys.stderr,
        )
    return 1 if offenders else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
