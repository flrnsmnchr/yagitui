"""Shared base for the regression tests.

Each test gets its own temporary git repository, starts the real yagitui.exe in
an invisible console, presses keys and then looks at the repository.
"""

import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

YAGITUI_EXE = os.environ.get("YAGITUI_EXE")
CONSOLE_DRIVER_EXE = os.environ.get("CONSOLE_DRIVER_EXE")

# Exit codes as documented in README.md.
EXECUTED_FOR_COMMIT = 0
ERROR = 1
SCRIPT_WRITTEN = 2
CANCELLED = 3
EXECUTED = 4

# File names that a shell, PowerShell wildcards or git patterns would misread.
# "i.tsx" is what "[id].tsx" matches if it is taken as a pattern.
TRICKY_FILE_NAMES = [
    "-dash.txt",
    "[id].tsx",
    "a b.txt",
    "a$b.txt",
    "folder/new.txt",
    "i.tsx",
    "it's \u2019quoted\u2019.txt",
    "semi;colon.txt",
    "\u00e4.txt",
]

LEAVE_ALTERNATE_SCREEN = "\x1b[?1049l"
# Colors, cursor movements etc., and the window title (which ends with \x07).
ESCAPE_SEQUENCE = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]|\x1b\][^\x07]*\x07")


def find_git_folder():
    """The folder of git.exe that Git for Windows puts on PATH.

    In Git Bash, "git" is an internal git.exe instead. That one crashes when it
    starts an editor and sh.exe is not on PATH.
    """
    exec_path = subprocess.run(
        ["git", "--exec-path"], capture_output=True, encoding="utf-8", check=True
    ).stdout.strip()
    # The exec path is <installation>/mingw64/libexec/git-core.
    public_folder = Path(exec_path).parents[2] / "cmd"
    if (public_folder / "git.exe").exists():
        return public_folder
    return Path(shutil.which("git")).parent


class YagituiResult:
    def __init__(self, exit_code, raw_output):
        self.exit_code = exit_code
        # Everything that was visible at some time.
        self.screen = ESCAPE_SEQUENCE.sub("", raw_output)
        # What is left in the terminal after the fullscreen UI has closed.
        _, _, after_ui = raw_output.rpartition(LEAVE_ALTERNATE_SCREEN)
        self.after_exit = ESCAPE_SEQUENCE.sub("", after_ui)


class YagituiTestCase(unittest.TestCase):
    maxDiff = None

    def setUp(self):
        if not YAGITUI_EXE or not CONSOLE_DRIVER_EXE:
            self.fail("Run the tests with ctest, see README.md")
        temp = tempfile.TemporaryDirectory(prefix="yagitui-test-")
        self.addCleanup(temp.cleanup)
        self.temp = Path(temp.name)
        self.repo = self.temp / "repo"
        self.repo.mkdir()
        self.env = self._isolated_environment()
        self.git("init", "--quiet")

    def _isolated_environment(self):
        """The environment without anything that differs between computers."""
        ignored = {"PATH", "NODEFAULTCURRENTDIRECTORYINEXEPATH"}
        env = {
            name: value
            for name, value in os.environ.items()
            if name.upper() not in ignored and not name.upper().startswith("GIT_")
        }
        git_config = self.temp / "gitconfig"
        git_config.write_text(
            "[user]\nname = Test\nemail = test@example.invalid\n[init]\ndefaultBranch = main\n"
        )
        env["GIT_CONFIG_GLOBAL"] = str(git_config)
        env["GIT_CONFIG_NOSYSTEM"] = "1"
        env["GIT_CEILING_DIRECTORIES"] = str(self.temp)
        system = Path(os.environ["SystemRoot"])
        env["PATH"] = os.pathsep.join(
            map(str, [
                system / "System32",
                system / "System32" / "WindowsPowerShell" / "v1.0",
                find_git_folder(),
            ])
        )
        return env

    # --- Preparing the repository ---

    def git(self, *args, cwd=None, check=True):
        result = subprocess.run(
            ["git", *args],
            cwd=cwd or self.repo,
            env=self.env,
            capture_output=True,
            encoding="utf-8",
        )
        if check and result.returncode != 0:
            self.fail(f"git {args} failed: {result.stderr}")
        return result.stdout

    def write(self, name, content="new\n"):
        path = self.repo / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8", newline="")

    def commit(self, **files):
        """Commits files given as name=content, e.g. commit(notes="text")."""
        self.commit_files(files)

    def commit_files(self, files):
        for name, content in files.items():
            self.write(name, content)
        self.git("add", "--all")
        self.git("commit", "--quiet", "--message", "test")

    def lock_index(self):
        """Makes every git command that changes the index fail."""
        self.write(".git/index.lock", "")

    # --- Running yagitui ---

    def run_yagitui(self, *keys, cwd=None, env=None, program=YAGITUI_EXE):
        """Presses the keys in yagitui, or in a `program` that starts yagitui."""
        output_file = self.temp / "console-output.txt"
        driver = subprocess.run(
            [CONSOLE_DRIVER_EXE, output_file, program, *keys],
            cwd=cwd or self.repo,
            env=env or self.env,
            capture_output=True,
            encoding="utf-8",
        )
        self.assertEqual(driver.returncode, 0, driver.stderr)
        return YagituiResult(int(driver.stdout), output_file.read_text("utf-8", "replace"))

    def keys_to_select(self, name):
        """The key presses that move the selection from the first row to `name`."""
        return ["Down"] * list(self.status()).index(name)

    # --- Looking at the result ---

    def status(self):
        """The changed files in the order yagitui lists them, as {name: status code}."""
        output = self.git(
            "status", "--porcelain", "-z", "--no-renames", "--untracked-files=all"
        )
        return {record[3:]: record[:2] for record in output.split("\0") if record}

    def read(self, name):
        return (self.repo / name).read_text("utf-8")

    def exists(self, name):
        return (self.repo / name).exists()
