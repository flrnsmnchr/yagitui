"""What the list shows"""

import unittest

from yagitui_testcase import CANCELLED, EXECUTED_FOR_COMMIT, YagituiTestCase


class ListTest(YagituiTestCase):
    def test_clean_working_tree(self):
        self.commit(file="old")
        result = self.run_yagitui("s", "Down", "Esc")
        self.assertEqual(result.exit_code, CANCELLED)
        self.assertIn("Working tree is clean.", result.screen)

    def test_list_scrolls_to_the_selected_row(self):
        for number in range(120):
            self.write(f"file{number:03}")
        result = self.run_yagitui(*["Down"] * 100, "s", "Enter")
        self.assertIn("git add -- file100", result.screen)
        self.assertEqual(self.status()["file100"], "A ")

    def test_rename_is_shown_as_deleted_and_added_file(self):
        self.commit(before="content")
        self.git("mv", "before", "after")
        result = self.run_yagitui("Esc")
        self.assertIn("D  before", result.screen)
        self.assertIn("A  after", result.screen)

    def test_merge_conflict_is_listed_without_actions(self):
        self.commit(file="base")
        self.git("switch", "--quiet", "--create", "other")
        self.commit(file="other")
        self.git("switch", "--quiet", "main")
        self.commit(file="main")
        self.git("merge", "other", check=False)
        self.assertEqual(self.status(), {"file": "UU"})

        result = self.run_yagitui("s", "r", "d", "c")
        self.assertEqual(result.exit_code, EXECUTED_FOR_COMMIT)
        self.assertIn("(not supported)", result.screen)
        self.assertEqual(self.status(), {"file": "UU"})


if __name__ == "__main__":
    unittest.main()
