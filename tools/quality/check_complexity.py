#!/usr/bin/env python3
"""Fail when a change makes a C or C++ function too complex, long or wide.

A function is flagged when it is over a limit AND is either new or worse than it
was in the base revision in the measure that is over. Code that was already over
a limit before the change does not block it, so touching a file in an old,
complex codebase does not fail the check, but making a function more complex
does. Generated font data and third-party code are skipped.

A function that has to grow by design (a switch with one case per supported
device) can carry the comment "complexity-allow: <reason>" in its body. The marker
is visible in review, and it exempts only that function.

Usage:
  check_complexity.py --base <rev>        files changed in <rev>...HEAD, compared with <rev>
  check_complexity.py --staged            files staged in the index, compared with HEAD
  check_complexity.py --files a.cpp b.h   explicit files, absolute limits, every file must exist

Exit status: 0 clean, 1 a function is flagged, 2 the check could not run.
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

# (label, attribute on a lizard function, limit)
ALLOW_MARKER = "complexity-allow"

MEASURES = (
    ("CCN", "cyclomatic_complexity", MAX_CYCLOMATIC),
    ("lines", "nloc", MAX_FUNCTION_LINES),
    ("parameters", "parameter_count", MAX_PARAMETERS),
)


class CheckError(RuntimeError):
    pass


def run_git(args, cwd, allow_failure=False):
    result = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True, check=False)
    if result.returncode != 0:
        if allow_failure:
            return None
        raise CheckError(f"git {' '.join(args)} failed: {result.stderr.strip()}")
    return result.stdout


def wanted(path):
    return path.endswith(SOURCE_SUFFIXES) and not any(part in "/" + path for part in SKIP_PARTS)


def changed_files(args):
    if args.staged:
        names = run_git(["diff", "--cached", "--name-only", "--diff-filter=ACMR", "-z"], args.repo)
    else:
        names = run_git(["diff", "--name-only", "--diff-filter=ACMR", "-z", f"{args.base}...HEAD"], args.repo)
    return [n for n in names.split("\0") if n and wanted(n)]


def measure(source, filename):
    """Return {function long name: lizard function} for one source text."""
    try:
        import lizard
    except ImportError as error:
        raise CheckError("lizard is not installed; pip install lizard") from error
    found = {}
    for function in lizard.analyze_file.analyze_source_code(filename, source).function_list:
        kept = found.get(function.long_name)
        # Overloads with the same text: keep the most complex so none can hide.
        if kept is None or function.cyclomatic_complexity > kept.cyclomatic_complexity:
            found[function.long_name] = function
    return found


def allowed(function, lines):
    """True when the function's own body carries the allow marker."""
    return any(ALLOW_MARKER in line for line in lines[function.start_line - 1 : function.end_line])


def flagged(current, baseline, lines=()):
    """Describe each function that is over a limit and new or worse. baseline may be empty."""
    problems = []
    for name, function in sorted(current.items(), key=lambda item: item[1].start_line):
        if allowed(function, lines):
            continue
        before = baseline.get(name)
        reasons = []
        for label, attribute, limit in MEASURES:
            now = getattr(function, attribute)
            if now <= limit:
                continue
            if before is None:
                reasons.append(f"{label} {now} (new, limit {limit})")
            elif now > getattr(before, attribute):
                reasons.append(f"{label} {getattr(before, attribute)} -> {now} (limit {limit})")
        if reasons:
            problems.append((function.start_line, name, "; ".join(reasons)))
    return problems


def read_current(path, repo, staged):
    if staged:
        text = run_git(["show", f":{path}"], repo, allow_failure=True)
        if text is None:
            raise CheckError(f"cannot read staged file {path}")
        return text
    file = Path(repo) / path
    if not file.is_file():
        raise CheckError(f"file not found: {path}")
    return file.read_text(encoding="utf-8", errors="replace")


def read_baseline(path, repo, revision):
    text = run_git(["show", f"{revision}:{path}"], repo, allow_failure=True)
    return text or ""


def check(paths, repo, revision=None, staged=False):
    """Return a list of 'path:line: name: reasons' strings."""
    results = []
    for path in paths:
        source = read_current(path, repo, staged)
        current = measure(source, path)
        baseline = measure(read_baseline(path, repo, revision), path) if revision else {}
        for line, name, reasons in flagged(current, baseline, source.splitlines()):
            results.append(f"{path}:{line}: {name}: {reasons}")
    return results


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--base")
    mode.add_argument("--staged", action="store_true")
    mode.add_argument("--files", nargs="+")
    parser.add_argument("--repo", default=".")
    args = parser.parse_args(argv[1:])

    try:
        if args.files:
            missing = [f for f in args.files if not (Path(args.repo) / f).is_file()]
            if missing:
                raise CheckError(f"file not found: {', '.join(missing)}")
            problems = check([f for f in args.files if wanted(f)], args.repo)
        elif args.staged:
            problems = check(changed_files(args), args.repo, revision="HEAD", staged=True)
        else:
            problems = check(changed_files(args), args.repo, revision=args.base)
    except CheckError as error:
        print(error, file=sys.stderr)
        return 2

    for line in problems:
        print(line, file=sys.stderr)
    if problems:
        print(
            f"complexity: {len(problems)} function(s) over CCN {MAX_CYCLOMATIC}, {MAX_FUNCTION_LINES} lines or "
            f"{MAX_PARAMETERS} parameters that are new or got worse",
            file=sys.stderr,
        )
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
