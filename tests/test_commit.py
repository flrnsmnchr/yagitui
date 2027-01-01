"""Key c: execute and commit"""

import unittest

from yagitui_testcase import (
    CANCELLED,
    COMMITTED,
    ERROR,
    EXECUTED,
    SCRIPT_WRITTEN,
    YagituiTestCase,
)

MESSAGE_BEFORE = "test"


class CommitTest(YagituiTestCase):
    def setUp(self):
        super().setUp()
        self.commit(existing="old")
        self.write("file")

    def assert_nothing_committed(self):
        self.assertEqual(self.last_commit_message(), MESSAGE_BEFORE)

    def editor_that_writes(self, message):
        return {**self.env, "GIT_EDITOR": f"echo {message} >"}

    def test_message_is_taken_literally(self):
        message = 'fix "50%" of $HOME; \u00e4\u00f6\u00fc & c:\\ q'
        result = self.run_yagitui("s", "c", *message, "Enter")
        self.assertEqual(result.exit_code, COMMITTED)
        self.assertEqual(self.last_commit_message(), message)
        self.assertEqual(self.status(), {})

    def test_message_can_be_longer_than_the_screen(self):
        message = "long message " * 15 + "end"
        self.run_yagitui("s", "c", *message, "Enter")
        self.assertEqual(self.last_commit_message(), message)

    def test_empty_message_opens_the_editor(self):
        for message in ("", "  "):
            with self.subTest(message):
                self.write("file", f"content {message}")
                result = self.run_yagitui(
                    "s", "c", *message, "Enter", env=self.editor_that_writes("from editor")
                )
                self.assertEqual(result.exit_code, COMMITTED)
                self.assertEqual(self.last_commit_message(), "from editor")

    def test_cancelling_in_the_editor_does_not_commit(self):
        env = {**self.env, "GIT_EDITOR": "true"}  # leaves the message empty
        result = self.run_yagitui("s", "c", "Enter", env=env)
        self.assertEqual(result.exit_code, ERROR)
        self.assert_nothing_committed()
        self.assertEqual(self.status(), {"file": "A "})

    def test_escape_returns_to_the_list_and_keeps_the_actions(self):
        result = self.run_yagitui("s", "c", "m", "Esc", "Enter")
        self.assertEqual(result.exit_code, EXECUTED)
        self.assert_nothing_committed()
        self.assertEqual(self.status(), {"file": "A "})

    def test_ctrl_c_while_entering_the_message(self):
        result = self.run_yagitui("s", "c", "m", "Ctrl+C")
        self.assertEqual(result.exit_code, CANCELLED)
        self.assert_nothing_committed()
        self.assertEqual(self.status(), {"file": "??"})

    def test_data_loss_is_confirmed_before_the_message(self):
        self.write("existing", "new")
        self.git("add", "file")
        keys = ["r", "c", "y", *"message", "Enter"]
        result = self.run_yagitui(*self.keys_to_select("existing"), *keys)
        self.assertEqual(result.exit_code, COMMITTED)
        self.assertEqual(self.last_commit_message(), "message")
        self.assertEqual(self.read("existing"), "old")

    def test_other_keys_do_not_commit(self):
        self.git("add", "file")  # a commit would succeed
        for key, expected in {
            "Enter": EXECUTED,
            "q": SCRIPT_WRITTEN,
            "Esc": CANCELLED,
        }.items():
            with self.subTest(key):
                self.assertEqual(self.run_yagitui(key).exit_code, expected)
                self.assert_nothing_committed()

    def test_failed_command_does_not_commit(self):
        self.write("another")
        self.git("add", "another")  # a commit would succeed
        # Deleting fails because the file is opened for writing by this test.
        with open(self.repo / "file", "a", encoding="utf-8"):
            keys = ["d", "c", "y", *"message", "Enter"]
            result = self.run_yagitui(*self.keys_to_select("file"), *keys)
        self.assertEqual(result.exit_code, ERROR)
        self.assertIn("cannot delete the file", result.after_exit)
        self.assert_nothing_committed()

    def test_output_of_a_rejecting_hook_is_shown(self):
        self.write(".git/hooks/pre-commit", "#!/bin/sh\necho rejected by hook\nexit 1\n")
        result = self.run_yagitui("s", "c", *"message", "Enter")
        self.assertEqual(result.exit_code, ERROR)
        self.assertIn("rejected by hook", result.after_exit)
        self.assert_nothing_committed()

    def test_output_lines_start_in_the_first_column(self):
        result = self.run_yagitui("s", "c", *"message", "Enter")
        self.assertIn("1 file changed", result.after_exit)
        # A line feed without carriage return continues below the previous line.
        self.assertNotRegex(result.after_exit, r"(?<!\r)\n")


if __name__ == "__main__":
    unittest.main()
