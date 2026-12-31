"""Key r: discard changes or unstage"""

import unittest

from yagitui_testcase import EXECUTED, TRICKY_FILE_NAMES, YagituiTestCase


class RestoreTest(YagituiTestCase):
    def test_only_the_selected_file_is_restored(self):
        self.commit_files({name: "old" for name in TRICKY_FILE_NAMES})
        for selected in TRICKY_FILE_NAMES:
            with self.subTest(selected):
                for name in TRICKY_FILE_NAMES:
                    self.write(name, "changed")
                result = self.run_yagitui(*self.keys_to_select(selected), "r", "Enter", "y")
                self.assertEqual(result.exit_code, EXECUTED)
                restored = [name for name in TRICKY_FILE_NAMES if self.read(name) == "old"]
                self.assertEqual(restored, [selected])

    def test_deleted_file(self):
        self.commit(file="old")
        (self.repo / "file").unlink()
        self.run_yagitui("r", "Enter")
        self.assertEqual(self.read("file"), "old")
        self.assertEqual(self.status(), {})

    def test_unstage_modified_and_added_files(self):
        self.commit(old="1")
        self.write("old", "2")
        self.write("added")
        self.git("add", "--all")
        self.run_yagitui("r", "Down", "r", "Enter")
        self.assertEqual(self.status(), {"old": " M", "added": "??"})
        self.assertEqual(self.read("old"), "2")

    def test_staged_deletion_brings_the_file_back(self):
        self.commit(file="old")
        self.git("rm", "--quiet", "file")
        self.run_yagitui("r", "Enter")
        self.assertEqual(self.read("file"), "old")
        self.assertEqual(self.status(), {})

    def test_staged_deletion_does_not_overwrite_a_file_on_disk(self):
        self.commit(file="old")
        self.git("rm", "--quiet", "--cached", "file")
        self.write("file", "local changes")
        self.run_yagitui("r", "Enter")
        self.assertEqual(self.read("file"), "local changes")
        self.assertEqual(self.status(), {"file": " M"})

    def test_unstage_before_the_first_commit(self):
        self.write("file")
        self.git("add", "file")
        result = self.run_yagitui("r", "Enter")
        self.assertEqual(result.exit_code, EXECUTED)
        self.assertEqual(self.status(), {"file": "??"})


if __name__ == "__main__":
    unittest.main()
