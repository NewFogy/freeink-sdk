#!/usr/bin/env python3
"""Fail when a change adds tool or assistant attribution to sources or history.

Scans only lines a change adds, so existing upstream text is never flagged.

Usage:
  check_no_ai_markers.py --base <rev>      lines added in <rev>..HEAD, plus those commit messages
  check_no_ai_markers.py --staged          lines added in the index
  check_no_ai_markers.py --worktree        lines added in the working tree
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from attribution_rules import find_attribution

# Paths whose added lines are never scanned: binary assets, vendored licence texts,
# and the guard's own rules and tests, which must contain the words they reject.
SKIP_SUFFIXES = (".bin", ".png", ".jpg", ".jpeg", ".gif", ".bmp", ".ttf", ".otf", ".woff", ".woff2", ".epub", ".zip")
SKIP_PREFIXES = ("licenses/", "tools/quality/")

HUNK_PATTERN = re.compile(r"^@@ -(?P<old_start>\d+)(?:,(?P<old_count>\d+))? \+(?P<start>\d+)(?:,(?P<count>\d+))? @@")


def run_git(args, cwd):
    result = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True, check=False)
    if result.returncode != 0:
        raise RuntimeError(f"git {' '.join(args)} failed: {result.stderr.strip()}")
    return result.stdout


def added_lines(diff_text):
    """Yield (path, line_number, text) for every added line in a unified diff.

    A diff body line is told from a header line by the hunk's own line counts, never by
    its text: an added line "++ x" is written "+++ x", the same as a file header.
    """
    path = None
    line_number = 0
    old_left = 0
    new_left = 0
    for raw in diff_text.splitlines():
        if old_left > 0 or new_left > 0:
            marker = raw[:1]
            if marker == "+":
                new_left -= 1
                yield path, line_number, raw[1:]
                line_number += 1
            elif marker == "-":
                old_left -= 1
            elif marker == " " or raw == "":
                old_left -= 1
                new_left -= 1
                line_number += 1
            # "\\ No newline at end of file" belongs to the hunk but is not a line.
            continue
        if raw.startswith("+++ "):
            target = raw[4:]
            path = None if target == "/dev/null" else target.removeprefix("b/")
            continue
        hunk = HUNK_PATTERN.match(raw)
        if hunk:
            line_number = int(hunk.group("start"))
            old_left = int(hunk.group("old_count") if hunk.group("old_count") is not None else 1)
            new_left = int(hunk.group("count") if hunk.group("count") is not None else 1)


def scannable(path):
    return not (path.endswith(SKIP_SUFFIXES) or path.startswith(SKIP_PREFIXES))


def scan_diff(diff_text):
    findings = []
    for path, number, text in added_lines(diff_text):
        if not scannable(path):
            continue
        for _, rule, line in find_attribution(text):
            findings.append(f"{path}:{number}: {rule}: {line}")
    return findings


def scan_untracked(cwd):
    """Scan whole untracked files, which `git diff` never lists."""
    findings = []
    names = run_git(["ls-files", "--others", "--exclude-standard", "-z"], cwd).split("\0")
    for name in filter(None, names):
        if not scannable(name):
            continue
        try:
            text = (Path(cwd) / name).read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        for number, rule, line in find_attribution(text):
            findings.append(f"{name}:{number}: {rule}: {line}")
    return findings


def scan_commit_messages(base, cwd):
    findings = []
    shas = run_git(["rev-list", f"{base}..HEAD"], cwd).split()
    for sha in shas:
        message = run_git(["show", "-s", "--format=%B", sha], cwd)
        for number, rule, line in find_attribution(message):
            findings.append(f"commit {sha[:8]} line {number}: {rule}: {line}")
    return findings


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--base", help="revision to compare HEAD against")
    mode.add_argument("--staged", action="store_true")
    mode.add_argument("--worktree", action="store_true")
    parser.add_argument("--repo", default=".", help="repository to scan (default: current directory)")
    args = parser.parse_args(argv[1:])

    try:
        if args.base:
            diff = run_git(["diff", "--unified=0", "--no-color", "--no-ext-diff", f"{args.base}...HEAD"], args.repo)
            findings = scan_diff(diff) + scan_commit_messages(args.base, args.repo)
        elif args.staged:
            findings = scan_diff(run_git(["diff", "--cached", "--unified=0", "--no-color", "--no-ext-diff"], args.repo))
        else:
            findings = scan_diff(run_git(["diff", "--unified=0", "--no-color", "--no-ext-diff"], args.repo))
            findings += scan_untracked(args.repo)
    except RuntimeError as error:
        print(error, file=sys.stderr)
        return 2

    for finding in findings:
        print(finding, file=sys.stderr)
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
