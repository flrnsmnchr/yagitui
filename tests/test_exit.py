"""Exit codes, confirmation and error messages"""

import unittest

from yagitui_testcase import (
    CANCELLED,
    ERROR,
    EXECUTED,
    EXECUTED_FOR_COMMIT,
    YagituiTestCase,
)


class ExitCodeTest(YagituiTestCase):
    def test_exit_codes(self):
        self.write("file")
        for key, expected in {
            "c": EXECUTED_FOR_COMMIT,
            "Enter": EXECUTED,
            "Esc": CANCELLED,
            "Ctrl+C": CANCELLED,
        }.items():
            with self.subTest(key):
                self.assertEqual(self.run_yagitui(key).exit_code, expected)

    def test_cancelling_executes_nothing(self):
        self.write("file")
        for key in ("Esc", "Ctrl+C"):
            with self.subTest(key):
                self.run_yagitui("s", key)
                self.assertEqual(self.status(), {"file": "??"})


class ConfirmationTest(YagituiTestCase):
    def test_n_returns_to_the_list(self):
        self.write("file")
        result = self.run_yagitui("d", "Enter", "n", "Esc")
        self.assertEqual(result.exit_code, CANCELLED)
        self.assertTrue(self.exists("file"))

    def test_ctrl_c_cancels(self):
        self.write("file")
        result = self.run_yagitui("d", "c", "Ctrl+C")
        self.assertEqual(result.exit_code, CANCELLED)
        self.assertTrue(self.exists("file"))


class ErrorTest(YagituiTestCase):
    def test_failed_command_is_shown_after_the_ui_has_closed(self):
        self.write("1-delete")
        self.write("2-stage")
        self.lock_index()
        result = self.run_yagitui("d", "Down", "s", "c", "y")
        self.assertEqual(result.exit_code, ERROR)
        self.assertIn("git add -- 2-stage", result.after_exit)
        self.assertIn("index.lock", result.after_exit)
        self.assertIn("1 of 2 commands were executed", result.after_exit)

    def test_outside_of_a_repository(self):
        result = self.run_yagitui(cwd=self.temp)
        self.assertEqual(result.exit_code, ERROR)
        self.assertIn("not a git repository", result.screen)


if __name__ == "__main__":
    unittest.main()
