# yagitui

`yagitui` is a small interactive terminal utility for preparing Git commands from `git status --porcelain`.

The program lets the user assign actions to supported files in a fullscreen TUI. Pressing `Enter` or `c` executes the selected commands directly. Pressing `q` writes the selected commands to `yagitui.ps1` without executing them. Pressing `Esc` exits without executing or writing anything.

![Screenshot](README.Screenshot.png)

## Current scope

Version 1 is intentionally limited:

- C++ application with a TUI built using `FTXUI`
- Windows only, intended for Windows 11
- build system based on `CMake` and `g++` / `MinGW64`
- reads `git status --porcelain`
- runs anywhere inside a Git working tree
- shows only files; files in untracked folders are listed individually
- shows one row per Git status entry
- shows the command that would be executed or written for the current selection
- shows already staged files and allows them to be unstaged

## Supported Git states

Actions are available for these porcelain states:

- `??` untracked file
- ` M` modified unstaged tracked file
- `M ` modified staged tracked file
- `MM` modified staged file with further unstaged changes
- `A ` newly added staged file
- `AM` newly added staged file with further unstaged changes
- ` D` deleted unstaged tracked file
- `D ` deleted staged tracked file

Files in any other state, such as conflicts (`UU`, `AA`, ...), are shown as `(not supported)`. No action can be assigned to them.

Renames are shown as a deleted file and an added file.

## Supported actions

The program records pending actions by key press. It does not execute them immediately.

- `s`
  - on `??`, ` M`, ` D`, `MM` and `AM`: `git add -- <file>`
- `r`
  - on ` M`: `git restore -- <file>`
  - on ` D`: `git restore -- <file>`
  - on `M `: `git restore --staged -- <file>`
  - on `A `: `git restore --staged -- <file>`
  - on `D `: `git restore --staged --worktree -- <file>`, or only `--staged` if the file still exists on disk
  - on staged files in a repository without commits: `git rm --cached -- <file>`
- `d`
  - on `??`: `Remove-Item -LiteralPath <file>` (nested Git repositories cannot be deleted)
- `x`
  - clears the pending action for the selected row

The commands are shown in PowerShell syntax. When they are executed directly, `yagitui` calls `git` and deletes files itself, without a shell. File names are always taken literally, including spaces and characters such as `[`, `$` or `;`.

## UI behavior

- fullscreen terminal UI
- current row is highlighted, long lists scroll
- a help area shows the available keys
- only one action can be recorded per file at a time

Navigation and exit:

- `Up` / `Down` or `j` / `k` move the selection
- `Enter` executes the selected commands
- `c` executes the selected commands and signals "commit" through the exit code
- `q` writes `yagitui.ps1` to the current directory without executing
- `Esc` or `Ctrl+C` exits without executing or writing

If `Enter` or `c` would delete a file or discard unstaged changes, the program asks for confirmation (`y` / `n`) first.

## Exit codes

| Code | Meaning |
| ---- | ------- |
| 0 | `c`: commands executed, the caller should commit |
| 1 | error |
| 2 | `q`: `yagitui.ps1` written |
| 3 | `Esc` or `Ctrl+C`: cancelled |
| 4 | `Enter`: commands executed |

`c` also returns 0 if no action was selected, because files may already be staged.

## Commit wrapper

`scripts/yagitui-commit.ps1` starts `yagitui` and runs `git commit` if you leave it with `c`. The build copies the script next to `yagitui.exe`; keep both files in the same folder. Run it inside a Git repository:

```powershell
yagitui-commit.ps1
yagitui-commit.ps1 -m "my message"
```

Without a message, Git opens its editor. All arguments are passed on to `git commit`.

The wrapper returns the exit code of `git commit`, or the exit code of `yagitui` if no commit was started.

## Build

`yagitui` uses `FTXUI`.

The build tries to find an installed `ftxui` package first. If it is not available, `CMake` downloads `FTXUI` automatically via `FetchContent`.

Example:

```powershell
cmake -S . -B build
cmake --build build
```

## Tests

The regression tests need Python 3 (no extra packages) and Windows 10 1809 or newer. They are built together with the program:

```powershell
ctest --test-dir build -j 6 --output-on-failure
```

Each test creates a temporary Git repository, starts the real `yagitui.exe` in an invisible console, presses keys and checks the repository afterwards. A new `tests/test_*.py` file is picked up automatically.

To build without tests, configure with `-DYAGITUI_BUILD_TESTS=OFF`.

## Source code

| File | Purpose |
| ---- | ------- |
| `src/main.cpp` | overall flow and exit codes |
| `src/ui.*` | fullscreen UI: drawing and keys |
| `src/file_entry.*` | file states and the actions allowed on them |
| `src/operations.*` | turns actions into commands and executes them |
| `src/powershell.*` | preview text and `yagitui.ps1` |
| `src/repository.*` | reads the repository status |
| `src/git_process.*` | starts `git.exe` |
| `src/console.*` | Windows console settings |
| `scripts/yagitui-commit.ps1` | wrapper that commits after `c` |
| `tests/yagitui_testcase.py` | shared base of all tests |
| `tests/console_driver.cpp` | invisible console that presses the keys |

## Run

Run the program inside a Git repository:

```powershell
.\build\yagitui.exe
```

## Error handling

- if a Git command fails, the program shows the Git error message and exits with code 1
- if a selected command fails, the remaining commands are not executed; the message states how many were executed before
- `yagitui.ps1` also stops at the first command that fails
- if `yagitui.ps1` cannot be written, the program exits with an error message
- `git.exe` is only searched on `PATH`, never in the current directory
