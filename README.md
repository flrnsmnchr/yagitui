# yagitui

`yagitui` is a small interactive terminal utility for preparing Git commands from `git status --porcelain`.

The program lets the user assign actions to supported files in a fullscreen TUI. Pressing `Enter` executes the selected commands directly. Pressing `q` writes the selected commands to `yagitui.ps1` without executing them. Pressing `Esc` exits without executing or writing anything.

![Screenshot](README.Screenshot.png)

## Current scope

Version 1 is intentionally limited:

- C++ application with a TUI built using `FTXUI`
- intended for Windows 11
- build system based on `CMake` and `g++` / `MinGW64`
- reads `git status --porcelain`
- runs inside a Git working tree
- shows only files
- shows one row per Git status entry
- shows the exact porcelain line
- shows the command that would be executed or written for the current selection
- shows already staged files and allows them to be unstaged
- executes commands directly on `Enter`
- writes commands to `yagitui.ps1` on `q`
- exits without action on `Esc`

## Supported Git states

The first version only supports these porcelain states:

- `??` untracked file
- ` M` modified unstaged tracked file
- `M ` modified staged tracked file
- `A ` newly added staged file
- ` D` deleted unstaged tracked file
- `D ` deleted staged tracked file

Any other state causes the program to abort before the interactive UI is shown.

Unsupported states include at least:

- mixed staged/unstaged states such as `MM`, `AM`, and `MD`
- rename states such as `R `, `RM`, and `RD`
- copy states such as `C `, `CM`, and `CD`
- unmerged/conflict states such as `DD`, `AU`, `UD`, `UA`, `DU`, `AA`, and `UU`
- ignored entries such as `!!`

## Supported actions

The program records pending actions by key press. It does not execute them immediately.

- `s`
  - on `??`: generates `git add <file>`
  - on ` M`: generates `git add <file>`
  - on ` D`: generates `git add <file>`
- `r`
  - on ` M`: generates `git restore <file>`
  - on `M `: generates `git restore --staged <file>`
  - on `A `: generates `git restore --staged <file>`
  - on ` D`: generates `git restore <file>`
  - on `D `: generates `git restore --staged <file>; git restore <file>`
- `d`
  - on `??`: generates `rm <file>`
- `x`
  - clears the pending action for the selected row

## UI behavior

- fullscreen terminal UI
- current row is highlighted
- each row shows:
  - the exact `git status --porcelain` line
  - the command that would be executed or written to `yagitui.ps1`
- a help area shows the available keys
- if there are no changed files, the view is empty except for the surrounding UI
- only one action can be recorded per file at a time

Default navigation:

- `Up` / `Down`
- `j` / `k`
- `Enter` executes the selected commands directly
- `q` writes `yagitui.ps1` without executing
- `Esc` exits without executing or writing

## Build

`yagitui` uses `FTXUI`.

The build tries to find an installed `ftxui` package first. If it is not available, `CMake` downloads `FTXUI` automatically via `FetchContent`.

Example:

```powershell
cmake -S . -B build
cmake --build build
```

## Run

Run the program from the root of a Git repository:

```powershell
.\build\yagitui.exe
```

After assigning actions, press `Enter` to execute the selected commands directly, press `q` to write `yagitui.ps1`, or press `Esc` to exit without action.

## Error handling

- if `git status --porcelain` fails, the program exits and shows the Git error message
- if an unsupported state is detected, the program exits before showing the interactive UI
- if unsupported states are present, the program neither executes commands nor writes `yagitui.ps1`
- if `yagitui.ps1` cannot be written, the program exits with an error message
- when unsupported states are detected, the error output identifies the offending files and their status codes

## Assumptions and limitations

- the program is assumed to be started in the root of a Git repository
- file paths are currently assumed not to contain spaces
- renamed files are not supported
- copy states are not supported
- unmerged/conflict states are not supported
- mixed staged/unstaged states such as `MM`, `AM`, and `MD` are not supported

If an unsupported state is detected, the program exits with an error and does not execute commands or generate `yagitui.ps1`.
