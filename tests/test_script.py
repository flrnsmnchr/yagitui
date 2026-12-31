"""Key q: write yagitui.ps1"""

import shutil
import subprocess
import unittest

from yagitui_testcase import SCRIPT_WRITTEN, TRICKY_FILE_NAMES, YagituiTestCase

WINDOWS_POWERSHELL = shutil.which("powershell")
POWERSHELL_7 = shutil.which("pwsh")


class ScriptTest(YagituiTestCase):
    def run_script(self, powershell):
        # Started in another folder, the script has to find the repository itself.
        return subprocess.run(
            [powershell, "-NoProfile", "-ExecutionPolicy", "Bypass",
             "-File", self.repo / "yagitui.ps1"],
            cwd=self.temp,
            env=self.env,
            capture_output=True,
            text=True,
            errors="replace",
        )

    def check_script_performs_the_actions(self, powershell):
        self.commit(changed="old")
        self.write("changed", "new")
        for name in TRICKY_FILE_NAMES:
            self.write(name)
        before = self.status()

        keys = []
        for name in before:
            action = {"changed": "r", "[id].tsx": "d"}.get(name, "s")
            keys += [action, "Down"]
        result = self.run_yagitui(*keys, "q")

        self.assertEqual(result.exit_code, SCRIPT_WRITTEN)
        self.assertEqual(self.status(), {**before, "yagitui.ps1": "??"}, "q must not execute")

        script = self.run_script(powershell)
        self.assertEqual(script.returncode, 0, script.stderr)
        self.assertEqual(self.read("changed"), "old")
        self.assertFalse(self.exists("[id].tsx"))
        staged = {name: "A " for name in TRICKY_FILE_NAMES if name != "[id].tsx"}
        self.assertEqual(self.status(), {**staged, "yagitui.ps1": "??"})

    def test_windows_powershell(self):
        self.check_script_performs_the_actions(WINDOWS_POWERSHELL)

    @unittest.skipUnless(POWERSHELL_7, "PowerShell 7 is not installed")
    def test_powershell_7(self):
        self.check_script_performs_the_actions(POWERSHELL_7)

    def test_script_stops_at_the_first_failure(self):
        self.write("1-stage")
        self.write("2-delete")
        self.run_yagitui("s", "Down", "d", "q")
        self.lock_index()
        self.assertEqual(self.run_script(WINDOWS_POWERSHELL).returncode, 1)
        self.assertTrue(self.exists("2-delete"))


if __name__ == "__main__":
    unittest.main()
