"""How yagitui starts and finds git"""

import os
import unittest

from yagitui_testcase import CANCELLED, ERROR, YagituiTestCase


class EnvironmentTest(YagituiTestCase):
    def test_git_from_the_repository_is_not_executed(self):
        for name in ("git.bat", "git.cmd", "powershell.bat"):
            self.write(name, "@echo executed> \"%~dp0EXECUTED\"\r\n")
        result = self.run_yagitui("s", "Esc")
        self.assertEqual(result.exit_code, CANCELLED)
        self.assertFalse(self.exists("EXECUTED"))

    def test_starts_without_mingw_dlls_and_reports_missing_git(self):
        # Only Windows itself is on PATH. If yagitui.exe needed another DLL, it
        # would not get as far as looking for git.
        env = {**self.env, "PATH": os.path.join(os.environ["SystemRoot"], "System32")}
        result = self.run_yagitui(env=env)
        self.assertEqual(result.exit_code, ERROR)
        self.assertIn("git.exe was not found on PATH", result.screen)


if __name__ == "__main__":
    unittest.main()
