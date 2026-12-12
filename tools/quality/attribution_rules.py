"""Shared rules for the attribution and commit-message guards.

The project keeps its history and sources free of tool or assistant attribution.
These patterns are used by check_commit_msg.py and check_no_ai_markers.py.

Vendor names are assembled from fragments so this file does not contain the very
words it rejects.
"""

import re

COMMIT_TYPES = ("feat", "fix", "refactor", "docs", "test", "chore", "perf")
MAX_SUMMARY_LENGTH = 50

SUBJECT_PATTERN = re.compile(
    r"^(?P<type>" + "|".join(COMMIT_TYPES) + r")(?:\((?P<scope>[a-z0-9_.-]+)\))?: (?P<summary>\S.*)$"
)

VENDOR_NAMES = [
    "cla" + "ude",
    "anthr" + "opic",
    "chat" + "gpt",
    "open" + "ai",
    "co" + "pilot",
    "co" + "dex",
    "gem" + "ini",
]
_VENDORS = "(" + "|".join(VENDOR_NAMES) + ")"
_MODEL_WORDS = r"(\bai\b|\bllm\b|\bgpt\b)"

# Each entry: (rule name, compiled pattern). Matched case-insensitively per line.
ATTRIBUTION_PATTERNS = [
    (
        "co-author trailer for a tool",
        re.compile(r"^\s*co-authored-by:.*(" + _VENDORS + r"|\b(ai|llm|bot)\b)", re.I),
    ),
    (
        "generated-by notice",
        re.compile(r"\b(generated|written|authored|created)\s+(with|by|using)\b.*(" + _VENDORS + "|" + _MODEL_WORDS + ")", re.I),
    ),
    ("session trailer", re.compile(r"\b(" + VENDOR_NAMES[0] + r"|assistant)[- ]session\b", re.I)),
    ("vendor address or link", re.compile(r"noreply@" + VENDOR_NAMES[1] + r"\.com|" + VENDOR_NAMES[0] + r"\.(ai|com)/", re.I)),
    ("vendor name", re.compile(r"\b" + _VENDORS + r"\b", re.I)),
    ("model reference", re.compile(r"\b(llm|large language model)\b|\bgpt[- ]?\d|\bas an ai\b|\bai[- ]generated\b", re.I)),
    ("robot marker", re.compile("\U0001F916")),
]


def find_attribution(text):
    """Return a list of (line_number, rule_name, line) for every offending line."""
    findings = []
    for number, line in enumerate(text.splitlines(), start=1):
        for name, pattern in ATTRIBUTION_PATTERNS:
            if pattern.search(line):
                findings.append((number, name, line.strip()))
                break
    return findings
