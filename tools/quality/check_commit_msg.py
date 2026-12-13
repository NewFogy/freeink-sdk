#!/usr/bin/env python3
"""Validate a commit message: format and no tool attribution.

Usage:
  check_commit_msg.py <message-file>
  check_commit_msg.py --range <base-rev>     every commit in <base-rev>..HEAD

Format: "<type>: <summary>" with the summary at most 50 characters. Merge commits
(in the editor form) and revert commits are exempt from the format rule but not from
the attribution rule. A breaking-change mark ("feat!:") is not accepted: the types
are the list in attribution_rules.py, with an optional (scope).
"""

import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from attribution_rules import COMMIT_TYPES, MAX_SUMMARY_LENGTH, SUBJECT_PATTERN, find_attribution


def strip_comments(message):
    return "\n".join(line for line in message.splitlines() if not line.startswith("#"))


def check_message(message, editor_message=True):
    """Return a list of human-readable problems; empty means the message is fine.

    `editor_message` is True for the text of a commit being written (the commit-msg hook): lines starting with # are
    the editor's help and are dropped, and a "Merge " subject is a merge git made. It is False for a commit already in
    history: nothing is dropped (a # line is content) and nothing is exempt as a merge, because real merges are left
    out of the range before this is called.
    """
    cleaned = (strip_comments(message) if editor_message else message).strip()
    if not cleaned:
        return ["commit message is empty"]

    problems = []
    subject = cleaned.splitlines()[0]
    exempt = ("Merge ", "Revert ", "fixup! ", "squash! ") if editor_message else ("Revert ",)
    if not subject.startswith(exempt):
        match = SUBJECT_PATTERN.match(subject)
        if not match:
            problems.append(
                "subject must look like '<type>: <summary>' with type one of " + ", ".join(COMMIT_TYPES)
            )
        elif len(match.group("summary")) > MAX_SUMMARY_LENGTH:
            problems.append(
                f"summary is {len(match.group('summary'))} characters; the limit is {MAX_SUMMARY_LENGTH}"
            )

    for number, rule, line in find_attribution(cleaned):
        problems.append(f"line {number}: {rule}: {line}")
    return problems


def check_range(base, repo="."):
    """Check every commit in base..HEAD. Returns a list of 'sha: problem' strings."""
    listing = subprocess.run(
        ["git", "rev-list", "--no-merges", f"{base}..HEAD"], cwd=repo, capture_output=True, text=True, check=False
    )
    if listing.returncode != 0:
        raise RuntimeError(f"git rev-list failed: {listing.stderr.strip()}")
    problems = []
    for sha in listing.stdout.split():
        body = subprocess.run(
            ["git", "show", "-s", "--format=%B", sha], cwd=repo, capture_output=True, text=True, check=True
        ).stdout
        problems += [f"{sha[:8]}: {problem}" for problem in check_message(body, editor_message=False)]
    return problems


def main(argv):
    if len(argv) == 3 and argv[1] == "--range":
        try:
            problems = check_range(argv[2])
        except RuntimeError as error:
            print(error, file=sys.stderr)
            return 2
    elif len(argv) == 2 and not argv[1].startswith("--"):
        problems = check_message(Path(argv[1]).read_text(encoding="utf-8"))
    else:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    for problem in problems:
        print(f"commit message: {problem}", file=sys.stderr)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
