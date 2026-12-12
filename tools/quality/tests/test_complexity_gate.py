"""Tests for tools/quality/check_complexity.py (needs `pip install lizard`).

The gate flags a function only when it is over a limit and new or worse than at the base.

Run: python3 -m unittest discover -s tools/quality/tests -p 'test_*.py'
"""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / "tools" / "quality" / "check_complexity.py"

SIMPLE = "int add(int a, int b) {\n  return a + b;\n}\n"


def branchy(count):
    body = "".join(f"  if (x == {i}) return {i};\n" for i in range(count))
    return f"int pick(int x) {{\n{body}  return -1;\n}}\n"


def wide(count):
    params = ", ".join(f"int p{i}" for i in range(count))
    return f"int many({params}) {{\n  return p0;\n}}\n"


def long_function(lines):
    body = "".join(f"  total += {i};\n" for i in range(lines))
    return f"int total_of() {{\n  int total = 0;\n{body}  return total;\n}}\n"


class ComplexityGateTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.repo = Path(self.tmp.name)
        self.git("init", "-q", "-b", "develop")
        self.git("config", "user.email", "dev@example.com")
        self.git("config", "user.name", "Dev")
        self.git("config", "commit.gpgsign", "false")
        self.write("seed.cpp", SIMPLE)
        self.commit("chore: seed")
        self.base = self.git("rev-parse", "HEAD").strip()

    def git(self, *args):
        return subprocess.run(["git", *args], cwd=self.repo, capture_output=True, text=True, check=True).stdout

    def write(self, name, text):
        path = self.repo / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)

    def commit(self, message):
        self.git("add", "-A")
        self.git("commit", "-q", "-m", message)

    def run_gate(self, *flags):
        result = subprocess.run(
            [sys.executable, str(SCRIPT), "--repo", str(self.repo), *flags],
            capture_output=True,
            text=True,
            check=False,
        )
        return result.returncode, result.stderr

    def test_simple_function_passes(self):
        self.write("a.cpp", SIMPLE)
        self.commit("feat: add helper")
        self.assertEqual(self.run_gate("--base", self.base)[0], 0)

    def test_function_at_the_cyclomatic_limit_passes(self):
        self.write("a.cpp", branchy(14))  # 14 ifs + 1 = complexity 15
        self.commit("feat: add chooser")
        self.assertEqual(self.run_gate("--base", self.base)[0], 0)

    def test_function_over_the_cyclomatic_limit_fails(self):
        self.write("a.cpp", branchy(15))  # complexity 16
        self.commit("feat: add chooser")
        code, err = self.run_gate("--base", self.base)
        self.assertEqual(code, 1)
        self.assertIn("a.cpp", err)
        self.assertIn("pick", err)

    def test_too_many_parameters_fails(self):
        self.write("a.cpp", wide(8))
        self.commit("feat: add wide function")
        self.assertEqual(self.run_gate("--base", self.base)[0], 1)

    def test_seven_parameters_pass(self):
        self.write("a.cpp", wide(7))
        self.commit("feat: add wide function")
        self.assertEqual(self.run_gate("--base", self.base)[0], 0)

    def test_overlong_function_fails(self):
        self.write("a.cpp", long_function(110))
        self.commit("feat: add long function")
        self.assertEqual(self.run_gate("--base", self.base)[0], 1)

    def test_untouched_complex_file_is_ignored(self):
        self.write("old.cpp", branchy(30))
        self.commit("chore: import legacy file")
        base = self.git("rev-parse", "HEAD").strip()
        self.write("new.cpp", SIMPLE)
        self.commit("feat: add helper")
        self.assertEqual(self.run_gate("--base", base)[0], 0)

    def test_generated_font_data_is_skipped(self):
        self.write("lib/EpdFont/builtinFonts/big.h", branchy(40))
        self.commit("chore: regenerate fonts")
        self.assertEqual(self.run_gate("--base", self.base)[0], 0)

    def test_non_source_files_are_ignored(self):
        self.write("notes.md", branchy(40))
        self.commit("docs: add notes")
        self.assertEqual(self.run_gate("--base", self.base)[0], 0)

    def test_deleted_file_is_not_an_error(self):
        self.git("rm", "-q", "seed.cpp")
        self.commit("chore: drop seed")
        self.assertEqual(self.run_gate("--base", self.base)[0], 0)

    def test_staged_mode_checks_the_index(self):
        self.write("a.cpp", branchy(20))
        self.git("add", "a.cpp")
        self.assertEqual(self.run_gate("--staged")[0], 1)

    def test_explicit_files_mode(self):
        self.write("a.cpp", branchy(20))
        self.assertEqual(self.run_gate("--files", "a.cpp")[0], 1)
        self.assertEqual(self.run_gate("--files", "seed.cpp")[0], 0)

    def test_bad_revision_is_a_tool_error(self):
        self.assertEqual(self.run_gate("--base", "no-such-rev")[0], 2)

    # --- the ratchet: only new or worse functions are flagged -----------------------------

    def test_an_old_complex_function_does_not_block_an_unrelated_edit(self):
        self.write("old.cpp", branchy(30))
        self.commit("chore: import legacy file")
        base = self.git("rev-parse", "HEAD").strip()
        self.write("old.cpp", branchy(30) + SIMPLE.replace("add", "other"))
        self.commit("feat: add a helper next to it")
        self.assertEqual(self.run_gate("--base", base)[0], 0)

    def test_making_an_old_complex_function_worse_is_flagged(self):
        self.write("old.cpp", branchy(30))
        self.commit("chore: import legacy file")
        base = self.git("rev-parse", "HEAD").strip()
        self.write("old.cpp", branchy(31))
        self.commit("feat: one more branch")
        code, err = self.run_gate("--base", base)
        self.assertEqual(code, 1)
        self.assertIn("CCN 31 -> 32", err)

    def test_making_an_old_complex_function_simpler_passes_even_if_still_over(self):
        self.write("old.cpp", branchy(30))
        self.commit("chore: import legacy file")
        base = self.git("rev-parse", "HEAD").strip()
        self.write("old.cpp", branchy(20))
        self.commit("refactor: trim branches")
        self.assertEqual(self.run_gate("--base", base)[0], 0)

    def test_moving_an_old_function_down_the_file_is_not_a_change(self):
        self.write("old.cpp", branchy(30))
        self.commit("chore: import legacy file")
        base = self.git("rev-parse", "HEAD").strip()
        self.write("old.cpp", "// header comment\n// another\n\n" + branchy(30))
        self.commit("docs: add a header")
        self.assertEqual(self.run_gate("--base", base)[0], 0)

    def test_a_new_complex_function_in_an_old_file_is_flagged(self):
        self.write("old.cpp", SIMPLE)
        self.commit("chore: import file")
        base = self.git("rev-parse", "HEAD").strip()
        self.write("old.cpp", SIMPLE + branchy(20))
        self.commit("feat: add chooser")
        code, err = self.run_gate("--base", base)
        self.assertEqual(code, 1)
        self.assertIn("(new, limit 15)", err)

    def test_a_function_that_grows_past_the_length_limit_is_flagged(self):
        self.write("old.cpp", long_function(90))
        self.commit("chore: import file")
        base = self.git("rev-parse", "HEAD").strip()
        self.write("old.cpp", long_function(120))
        self.commit("feat: longer")
        code, err = self.run_gate("--base", base)
        self.assertEqual(code, 1)
        self.assertIn("lines", err)

    def test_a_new_file_is_held_to_the_limits(self):
        self.write("fresh.cpp", branchy(20))
        self.commit("feat: new file")
        self.assertEqual(self.run_gate("--base", self.base)[0], 1)

    # --- the allow marker -----------------------------------------------------------------

    def test_a_marked_function_is_exempt(self):
        self.write("old.cpp", branchy(10))
        self.commit("chore: import file")
        base = self.git("rev-parse", "HEAD").strip()
        marked = branchy(30).replace("int pick(int x) {\n", "int pick(int x) {\n  // complexity-allow: one case per device\n")
        self.write("old.cpp", marked)
        self.commit("feat: add cases")
        self.assertEqual(self.run_gate("--base", base)[0], 0)

    def test_the_marker_exempts_only_its_own_function(self):
        marked = branchy(30).replace("int pick(int x) {\n", "int pick(int x) {\n  // complexity-allow: one case per device\n")
        other = branchy(30).replace("pick", "other")
        self.write("fresh.cpp", marked + other)
        self.commit("feat: two functions")
        code, err = self.run_gate("--base", self.base)
        self.assertEqual(code, 1)
        self.assertIn("other", err)
        self.assertNotIn("pick", err)

    def test_a_marker_in_a_neighbouring_function_does_not_help(self):
        marked_simple = SIMPLE.replace("return a + b;", "// complexity-allow: not needed here\n  return a + b;")
        self.write("fresh.cpp", marked_simple + branchy(30))
        self.commit("feat: add chooser")
        self.assertEqual(self.run_gate("--base", self.base)[0], 1)

    # --- the check must never pass by not looking -----------------------------------------

    def test_a_missing_file_is_a_tool_error(self):
        code, err = self.run_gate("--files", "does-not-exist.cpp")
        self.assertEqual(code, 2)
        self.assertIn("file not found", err)

    def test_a_space_joined_file_list_is_a_tool_error_not_a_pass(self):
        # A shell that does not split its variables passes "a.cpp b.cpp" as one name.
        self.write("a.cpp", branchy(20))
        self.write("b.cpp", SIMPLE)
        self.assertEqual(self.run_gate("--files", "a.cpp b.cpp")[0], 2)

    def test_non_source_files_given_explicitly_are_not_an_error(self):
        self.write("notes.md", "text")
        self.assertEqual(self.run_gate("--files", "notes.md")[0], 0)


if __name__ == "__main__":
    unittest.main()
