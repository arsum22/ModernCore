# Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
import subprocess
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import update_readme

ROOT = Path(__file__).resolve().parent.parent


class TestUpdateReadme(unittest.TestCase):

    def test_latest_tag_matches_repo_state(self):
        tags = [t for t in update_readme.run_git(["tag", "--sort=-v:refname"]).splitlines() if t.strip()]
        self.assertTrue(tags, "repo has no tags")
        self.assertEqual(update_readme.latest_tag(), tags[0])

    def test_readme_blocks_are_in_sync(self):
        # check mode must pass on the committed tree.
        proc = subprocess.run(
            [sys.executable, "tools/update_readme.py", "--check"],
            capture_output=True, text=True, cwd=ROOT,
        )
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)

    def test_block_replace_roundtrip(self):
        text = (
            "hello <!-- AUTO:version -->`stale v0.0`<!-- /AUTO:version --> world\n"
            "second line 1\n"
        )
        out = update_readme.replace_block(text, "version", "`ModernCore v9.9`")
        self.assertIn("<!-- AUTO:version -->`ModernCore v9.9`<!-- /AUTO:version -->", out)
        self.assertIn("second line 1", out)
        self.assertNotIn("v0.0", out)

    def test_parse_descriptions_strips_suffix(self):
        block = "src/\n  core/  config and logging  (55 files, 14,282 lines)\n  gfx/  D3D9Bridge  (81 files, 42,043 lines)\n"
        descriptions = update_readme.parse_descriptions(block)
        self.assertEqual(descriptions["core"], "config and logging")
        self.assertEqual(descriptions["gfx"], "D3D9Bridge")

    def test_pluralization_english(self):
        self.assertEqual(update_readme.plural(1, "file"), "file")
        self.assertEqual(update_readme.plural(2, "file"), "files")
        self.assertEqual(update_readme.plural(1, "line"), "line")

    def test_pluralization_russian(self):
        files = ("файл", "файла", "файлов")
        self.assertEqual(update_readme.plural(1, files), "файл")
        self.assertEqual(update_readme.plural(2, files), "файла")
        self.assertEqual(update_readme.plural(5, files), "файлов")
        self.assertEqual(update_readme.plural(11, files), "файлов")
        self.assertEqual(update_readme.plural(21, files), "файл")
        lines = ("строка", "строки", "строк")
        self.assertEqual(update_readme.plural(2, lines), "строки")
        self.assertEqual(update_readme.plural(5, lines), "строк")

    def test_version_in_readme_and_totals(self):
        for name in ("README.md", "README_RU.md"):
            with self.subTest(name=name):
                text = (ROOT / name).read_text(encoding="utf-8")
                tags = update_readme.latest_tag()
                self.assertIn(f"`ModernCore {tags}`", text)

        en = (ROOT / "README.md").read_text(encoding="utf-8")
        counts_by_dir = update_readme.dir_counts(ROOT)
        root_total = update_readme.count_root_files(ROOT)
        files = sum(f for f, _ in counts_by_dir.values()) + root_total[0]
        lines = sum(l for _, l in counts_by_dir.values()) + root_total[1]
        self.assertIn(f"{files} files", en)
        self.assertIn(f"{lines:,} lines", en)
        self.assertIn(f"Tests: {update_readme.test_file_count(ROOT)}", en)

    def test_tree_contains_all_src_dirs(self):
        counts_by_dir = update_readme.dir_counts(ROOT)
        for d in ("core", "gfx", "input", "retained", "sim", "ui"):
            self.assertIn(d, counts_by_dir)
            self.assertGreater(counts_by_dir[d][0], 0)


if __name__ == "__main__":
    unittest.main()
