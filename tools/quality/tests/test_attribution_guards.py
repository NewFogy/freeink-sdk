"""Tests for the commit-message and attribution guards in tools/quality.

Run: python3 -m unittest discover -s tools/quality/tests -p 'test_*.py'

Sample strings are built from fragments so this file does not contain the words
the guards reject.
"""

import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
QUALITY = ROOT / "tools" / "quality"
sys.path.insert(0, str(QUALITY))

import check_commit_msg  # noqa: E402
import check_no_ai_markers  # noqa: E402
from attribution_rules import find_attribution  # noqa: E402

VENDOR = "cla" + "ude"
OTHER_VENDOR = "open" + "ai"
PROTOCOL_VENDOR = "gem" + "ini"
MAKER = "anthr" + "opic"
TRAILER = f"Co-Authored-By: {VENDOR.capitalize()} <noreply@{MAKER}.com>"


class CommitMessageFormatTest(unittest.TestCase):
    def test_accepts_plain_typed_subject(self):
        self.assertEqual(check_commit_msg.check_message("feat: add paperdiy board profile\n"), [])

    def test_accepts_scope(self):
        self.assertEqual(check_commit_msg.check_message("fix(input): debounce key release\n"), [])

    def test_accepts_every_documented_type(self):
        for kind in ("feat", "fix", "refactor", "docs", "test", "chore", "perf"):
            with self.subTest(kind=kind):
                self.assertEqual(check_commit_msg.check_message(f"{kind}: tidy"), [])

    def test_rejects_missing_type(self):
        problems = check_commit_msg.check_message("add paperdiy board profile\n")
        self.assertEqual(len(problems), 1)
        self.assertIn("<type>: <summary>", problems[0])

    def test_rejects_unknown_type(self):
        self.assertTrue(check_commit_msg.check_message("wip: half done\n"))

    def test_rejects_summary_over_fifty_characters(self):
        problems = check_commit_msg.check_message("feat: " + "x" * 51)
        self.assertEqual(len(problems), 1)
        self.assertIn("51 characters", problems[0])

    def test_accepts_summary_of_exactly_fifty_characters(self):
        self.assertEqual(check_commit_msg.check_message("feat: " + "x" * 50), [])

    def test_merge_and_revert_skip_the_format_rule(self):
        self.assertEqual(check_commit_msg.check_message("Merge branch 'develop' into feat/x\n"), [])
        self.assertEqual(check_commit_msg.check_message('Revert "feat: add thing"\n'), [])

    def test_ignores_comment_lines_from_the_editor(self):
        self.assertEqual(check_commit_msg.check_message("fix: handle empty list\n# Please enter the message\n"), [])

    def test_rejects_empty_message(self):
        self.assertEqual(check_commit_msg.check_message("# only a comment\n"), ["commit message is empty"])

    def test_body_text_is_allowed(self):
        message = "fix: keep sleep wake on both keys\n\nThe wake mask now covers key A and key B.\n"
        self.assertEqual(check_commit_msg.check_message(message), [])


class AttributionRulesTest(unittest.TestCase):
    def rules(self, text):
        return [rule for _, rule, _ in find_attribution(text)]

    def test_flags_tool_co_author_trailer(self):
        self.assertEqual(self.rules(TRAILER), ["co-author trailer for a tool"])

    def test_flags_generic_bot_co_author(self):
        self.assertEqual(self.rules("Co-authored-by: some-bot <bot@example.com>"), ["co-author trailer for a tool"])

    def test_allows_human_co_author(self):
        self.assertEqual(self.rules("Co-authored-by: Ada Lovelace <ada@example.com>"), [])

    def test_flags_generated_by_notice(self):
        self.assertEqual(self.rules(f"Generated with {VENDOR.capitalize()} Code"), ["generated-by notice"])

    def test_flags_session_trailer(self):
        self.assertEqual(self.rules(f"{VENDOR.capitalize()}-Session: abc123"), ["session trailer"])

    def test_flags_vendor_link(self):
        self.assertEqual(self.rules(f"see https://{VENDOR}.ai/code/session_1"), ["vendor address or link"])

    def test_flags_vendor_name_in_code(self):
        self.assertEqual(self.rules(f"// written for {OTHER_VENDOR}"), ["vendor name"])

    def test_flags_model_reference(self):
        self.assertEqual(self.rules("// AI-generated helper"), ["model reference"])
        self.assertEqual(self.rules("As an AI language model"), ["model reference"])

    def test_flags_robot_marker(self):
        self.assertEqual(self.rules("\U0001F916 done"), ["robot marker"])

    def test_reports_line_numbers(self):
        findings = find_attribution("fine\nalso fine\n// AI-generated\n")
        self.assertEqual([number for number, _, _ in findings], [3])

    def test_ordinary_engineering_words_pass(self):
        for text in (
            "move the text cursor to the next line",
            "the assistant menu entry is hidden on touch devices",
            f"the {PROTOCOL_VENDOR} protocol is not supported",
            "generated headers are rebuilt by the build script",
            "email me about the paper kit",
            "raise the sample rate to 16 kHz",
        ):
            with self.subTest(text=text):
                # The protocol sample names a vendor, so that one is the single expected hit.
                expected = ["vendor name"] if PROTOCOL_VENDOR in text else []
                self.assertEqual(self.rules(text), expected)


class DiffScannerTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.repo = Path(self.tmp.name)
        self.git("init", "-q", "-b", "develop")
        self.git("config", "user.email", "dev@example.com")
        self.git("config", "user.name", "Dev")
        self.git("config", "commit.gpgsign", "false")
        (self.repo / "readme.txt").write_text("hello\n")
        self.commit("chore: seed")
        self.base = self.git("rev-parse", "HEAD").strip()

    def git(self, *args):
        result = subprocess.run(["git", *args], cwd=self.repo, capture_output=True, text=True, check=True)
        return result.stdout

    def commit(self, message):
        self.git("add", "-A")
        self.git("commit", "-q", "-m", message)

    def scan(self, *flags):
        script = QUALITY / "check_no_ai_markers.py"
        result = subprocess.run(
            [sys.executable, str(script), "--repo", str(self.repo), *flags],
            capture_output=True,
            text=True,
            check=False,
        )
        return result.returncode, result.stderr

    def test_clean_history_passes(self):
        (self.repo / "a.cpp").write_text("int add(int a, int b) { return a + b; }\n")
        self.commit("feat: add helper")
        code, err = self.scan("--base", self.base)
        self.assertEqual((code, err), (0, ""))

    def test_flags_added_line_with_file_and_line_number(self):
        (self.repo / "a.cpp").write_text(f"int x;\n// made by {VENDOR}\n")
        self.commit("feat: add file")
        code, err = self.scan("--base", self.base)
        self.assertEqual(code, 1)
        self.assertIn("a.cpp:2:", err)

    def test_flags_commit_message_trailer(self):
        (self.repo / "a.cpp").write_text("int x;\n")
        self.commit(f"feat: add file\n\n{TRAILER}")
        code, err = self.scan("--base", self.base)
        self.assertEqual(code, 1)
        self.assertIn("co-author trailer", err)

    def test_existing_lines_are_not_flagged(self):
        (self.repo / "old.md").write_text(f"{VENDOR} was here before us\n")
        self.commit("docs: seed notes")
        base = self.git("rev-parse", "HEAD").strip()
        (self.repo / "old.md").write_text(f"{VENDOR} was here before us\nnew clean line\n")
        self.commit("docs: extend notes")
        self.assertEqual(self.scan("--base", base)[0], 0)

    def test_deleted_lines_are_not_flagged(self):
        (self.repo / "old.md").write_text(f"{VENDOR} note\nkeep\n")
        self.commit("docs: seed notes")
        base = self.git("rev-parse", "HEAD").strip()
        (self.repo / "old.md").write_text("keep\n")
        self.commit("docs: drop note")
        self.assertEqual(self.scan("--base", base)[0], 0)

    def test_an_added_line_that_looks_like_a_file_header_cannot_hide_later_lines(self):
        # The added line "++ /dev/null" appears in a diff as "+++ /dev/null": the same text a
        # file header has. The scanner must tell content from headers by the hunk's line counts.
        (self.repo / "a.cpp").write_text(f"int x;\n++ /dev/null\n// made by {VENDOR}\n")
        self.commit("feat: add file")
        code, err = self.scan("--base", self.base)
        self.assertEqual(code, 1, err)
        self.assertIn("a.cpp:3:", err)

    def test_an_added_line_that_looks_like_another_file_header_keeps_the_real_path(self):
        (self.repo / "a.cpp").write_text(f"int x;\n++ b/innocent.txt\n// made by {VENDOR}\n")
        self.commit("feat: add file")
        code, err = self.scan("--base", self.base)
        self.assertEqual(code, 1, err)
        self.assertIn("a.cpp:3:", err)
        self.assertNotIn("innocent.txt", err)

    def test_a_removed_line_that_looks_like_a_header_does_not_swallow_the_next_added_line(self):
        (self.repo / "b.md").write_text("-- old\nkeep\n")
        self.commit("docs: seed")
        base = self.git("rev-parse", "HEAD").strip()
        (self.repo / "b.md").write_text(f"keep\n// made by {VENDOR}\n")
        self.commit("docs: change")
        code, err = self.scan("--base", base)
        self.assertEqual(code, 1, err)
        self.assertIn("b.md:2:", err)

    def test_licence_texts_are_skipped(self):
        (self.repo / "licenses").mkdir()
        (self.repo / "licenses" / "third-party.txt").write_text(f"Copyright {OTHER_VENDOR}\n")
        self.commit("docs: add licence text")
        self.assertEqual(self.scan("--base", self.base)[0], 0)

    def test_guard_files_are_exempt_but_siblings_are_not(self):
        (self.repo / "tools" / "quality").mkdir(parents=True)
        (self.repo / "tools" / "quality" / "rules.py").write_text("# AI-generated\n")
        self.commit("chore: add guard rules")
        self.assertEqual(self.scan("--base", self.base)[0], 0)
        (self.repo / "tools" / "other.py").write_text("# AI-generated\n")
        self.commit("chore: add helper")
        self.assertEqual(self.scan("--base", self.base)[0], 1)

    def test_staged_mode_flags_only_the_index(self):
        (self.repo / "a.cpp").write_text(f"// {VENDOR}\n")
        self.git("add", "a.cpp")
        self.assertEqual(self.scan("--staged")[0], 1)
        self.assertEqual(self.scan("--worktree")[0], 0)

    def test_worktree_mode_flags_untracked_new_files(self):
        (self.repo / "fresh.cpp").write_text(f"// {VENDOR}\n")
        code, err = self.scan("--worktree")
        self.assertEqual(code, 1)
        self.assertIn("fresh.cpp:1:", err)

    def test_worktree_mode_ignores_untracked_files_that_are_clean(self):
        (self.repo / "fresh.cpp").write_text("int x;\n")
        self.assertEqual(self.scan("--worktree")[0], 0)

    def test_worktree_mode_flags_unstaged_edits(self):
        (self.repo / "readme.txt").write_text(f"hello\n{VENDOR}\n")
        self.assertEqual(self.scan("--worktree")[0], 1)

    def test_bad_revision_is_a_tool_error_not_a_pass(self):
        self.assertEqual(self.scan("--base", "no-such-rev")[0], 2)


class CommitRangeTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.repo = Path(self.tmp.name)
        self.git("init", "-q", "-b", "develop")
        self.git("config", "user.email", "dev@example.com")
        self.git("config", "user.name", "Dev")
        self.git("config", "commit.gpgsign", "false")
        self.commit("chore: seed")
        self.base = self.git("rev-parse", "HEAD").strip()

    def git(self, *args):
        return subprocess.run(["git", *args], cwd=self.repo, capture_output=True, text=True, check=True).stdout

    def commit(self, message):
        self.commits = getattr(self, "commits", 0) + 1
        (self.repo / "f.txt").write_text(f"{self.commits}\n")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", message)

    def run_range(self):
        return subprocess.run(
            [sys.executable, str(QUALITY / "check_commit_msg.py"), "--range", self.base],
            cwd=self.repo,
            capture_output=True,
            text=True,
            check=False,
        )

    def test_clean_range_passes(self):
        self.commit("feat: first")
        self.commit("fix: second")
        self.assertEqual(self.run_range().returncode, 0)

    def test_empty_range_passes(self):
        self.assertEqual(self.run_range().returncode, 0)

    def test_reports_each_bad_commit(self):
        self.commit("feat: first")
        self.commit("not a typed subject")
        self.commit("fix: " + "y" * 60)
        result = self.run_range()
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stderr.count("commit message:"), 2)

    def test_catches_attribution_in_an_earlier_commit(self):
        self.commit(f"feat: first\n\n{TRAILER}")
        self.commit("fix: second")
        self.assertEqual(self.run_range().returncode, 1)

    def test_bad_base_is_a_tool_error(self):
        result = subprocess.run(
            [sys.executable, str(QUALITY / "check_commit_msg.py"), "--range", "no-such-rev"],
            cwd=self.repo,
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(result.returncode, 2)


class CommitMessageCliTest(unittest.TestCase):
    def run_cli(self, message):
        with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False) as handle:
            handle.write(message)
        self.addCleanup(os.unlink, handle.name)
        return subprocess.run(
            [sys.executable, str(QUALITY / "check_commit_msg.py"), handle.name],
            capture_output=True,
            text=True,
            check=False,
        )

    def test_exit_zero_for_good_message(self):
        self.assertEqual(self.run_cli("test: cover wake mask\n").returncode, 0)

    def test_exit_one_and_reason_for_bad_message(self):
        result = self.run_cli(f"feat: add thing\n\n{TRAILER}\n")
        self.assertEqual(result.returncode, 1)
        self.assertIn("commit message:", result.stderr)

    def test_usage_error_without_argument(self):
        result = subprocess.run([sys.executable, str(QUALITY / "check_commit_msg.py")], capture_output=True, text=True)
        self.assertEqual(result.returncode, 2)


if __name__ == "__main__":
    unittest.main()
