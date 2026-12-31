"""The wrapper script yagitui-commit.ps1"""

import shutil
import unittest
from pathlib import Path

from yagitui_testcase import (
    CANCELLED,
    ERROR,
    EXECUTED,
    SCRIPT_WRITTEN,
    YAGITUI_EXE,
    YagituiTestCase,
)

COMMITTED = 0


class CommitWrapperTest(YagituiTestCase):
    def setUp(self):
        super().setUp()
        self.commit(existing="old")
        self.write("file")
        # The build puts the wrapper next to yagitui.exe.
        self.wrapper = Path(YAGITUI_EXE).with_name("yagitui-commit.ps1")

    def run_wrapper(self, *keys, arguments='-m "my message"', env=None):
        launcher = self.temp / "start-wrapper.cmd"
        launcher.write_text(
            "@powershell -NoProfile -ExecutionPolicy Bypass "
            f'-File "{self.wrapper}" {arguments}\n'
        )
        return self.run_yagitui(*keys, program=launcher, env=env)

    def last_commit_message(self):
        return self.git("log", "-1", "--format=%s").strip()

    def test_c_commits_with_the_given_message(self):
        result = self.run_wrapper("s", "c")
        self.assertEqual(result.exit_code, COMMITTED)
        self.assertEqual(self.last_commit_message(), "my message")
        self.assertEqual(self.status(), {})

    def test_c_without_message_opens_the_editor(self):
        env = {**self.env, "GIT_EDITOR": "echo written in editor >"}
        result = self.run_wrapper("s", "c", arguments="", env=env)
        self.assertEqual(result.exit_code, COMMITTED)
        self.assertEqual(self.last_commit_message(), "written in editor")

    def test_other_keys_do_not_commit(self):
        # The file is already staged, so a commit would succeed.
        self.git("add", "file")
        for key, expected in {
            "Enter": EXECUTED,
            "q": SCRIPT_WRITTEN,
            "Esc": CANCELLED,
            "Ctrl+C": CANCELLED,
        }.items():
            with self.subTest(key):
                self.assertEqual(self.run_wrapper(key).exit_code, expected)
                self.assertEqual(self.last_commit_message(), "test")

    def test_failed_command_does_not_commit(self):
        self.lock_index()
        self.assertEqual(self.run_wrapper("s", "c").exit_code, ERROR)
        self.assertEqual(self.last_commit_message(), "test")

    def test_missing_program_does_not_commit(self):
        self.git("add", "file")
        self.wrapper = Path(shutil.copy(self.wrapper, self.temp))
        result = self.run_wrapper()
        self.assertEqual(result.exit_code, ERROR)
        self.assertIn("yagitui.exe was not found", result.screen)
        self.assertEqual(self.last_commit_message(), "test")


if __name__ == "__main__":
    unittest.main()
