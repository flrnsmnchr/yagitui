"""Key d: delete untracked files"""

import unittest

from yagitui_testcase import EXECUTED, TRICKY_FILE_NAMES, YagituiTestCase


class DeleteTest(YagituiTestCase):
    def test_only_the_selected_file_is_deleted(self):
        for selected in TRICKY_FILE_NAMES:
            with self.subTest(selected):
                for name in TRICKY_FILE_NAMES:
                    self.write(name)
                result = self.run_yagitui(*self.keys_to_select(selected), "d", "Enter", "y")
                self.assertEqual(result.exit_code, EXECUTED)
                deleted = [name for name in TRICKY_FILE_NAMES if not self.exists(name)]
                self.assertEqual(deleted, [selected])

    def test_started_in_a_subfolder(self):
        # Seen from the subfolder, "sub/file" would be the wrong file.
        self.write("sub/file")
        self.write("sub/sub/file")
        self.run_yagitui("d", "Enter", "y", cwd=self.repo / "sub")
        self.assertFalse(self.exists("sub/file"))
        self.assertTrue(self.exists("sub/sub/file"))

    def test_tracked_file_cannot_be_deleted(self):
        self.commit(file="old")
        self.write("file", "new")
        self.run_yagitui("d", "Enter")
        self.assertEqual(self.read("file"), "new")

    def test_nested_repository_cannot_be_deleted(self):
        self.write("nested/file")
        self.git("init", "--quiet", cwd=self.repo / "nested")
        self.git("commit", "--quiet", "--allow-empty", "--message", "x", cwd=self.repo / "nested")
        self.assertEqual(self.status(), {"nested/": "??"})
        self.run_yagitui("d", "Enter")
        self.assertTrue(self.exists("nested/file"))


if __name__ == "__main__":
    unittest.main()
