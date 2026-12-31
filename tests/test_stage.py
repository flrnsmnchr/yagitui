"""Key s: git add"""

import unittest

from yagitui_testcase import EXECUTED, TRICKY_FILE_NAMES, YagituiTestCase


class StageTest(YagituiTestCase):
    def test_file_names_are_taken_literally(self):
        for name in TRICKY_FILE_NAMES:
            self.write(name)
        result = self.run_yagitui(*["s", "Down"] * len(TRICKY_FILE_NAMES), "Enter")
        self.assertEqual(result.exit_code, EXECUTED)
        self.assertEqual(self.status(), {name: "A " for name in TRICKY_FILE_NAMES})

    def test_only_the_selected_file_is_staged(self):
        self.write("[id].tsx")
        self.write("i.tsx")
        self.run_yagitui(*self.keys_to_select("[id].tsx"), "s", "Enter")
        self.assertEqual(self.status(), {"[id].tsx": "A ", "i.tsx": "??"})

    def test_modified_and_deleted_files(self):
        self.commit(changed="old", removed="old")
        self.write("changed", "new")
        (self.repo / "removed").unlink()
        self.run_yagitui("s", "Down", "s", "Enter")
        self.assertEqual(self.status(), {"changed": "M ", "removed": "D "})

    def test_files_modified_again_after_staging(self):
        self.commit(old="1")
        self.write("old", "2")
        self.write("added", "2")
        self.git("add", "--all")
        self.write("old", "3")
        self.write("added", "3")
        self.assertEqual(self.status(), {"added": "AM", "old": "MM"})
        self.run_yagitui("s", "Down", "s", "Enter")
        self.assertEqual(self.status(), {"added": "A ", "old": "M "})

    def test_x_clears_the_action(self):
        self.write("file")
        self.run_yagitui("s", "x", "Enter")
        self.assertEqual(self.status(), {"file": "??"})


if __name__ == "__main__":
    unittest.main()
