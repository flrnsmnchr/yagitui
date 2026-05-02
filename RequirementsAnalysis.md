## Requirements

- Platform and stack are defined: C++, `FTXUI`, Windows 11, `MinGW64`, `g++`, `CMake`.
- The app runs inside a Git working tree and parses `git status --porcelain`.
- The UI is keyboard-driven and file-oriented.
- The user can assign actions to files by keystroke. Pressing a key records a pending action for later writing to a file. It does not execute the action immediately.
- A file can have only one selected action at a time.
- The program shall always write the generated commands to a file called `yagitui.sh`.
- Only files should be shown.
- For the current version, the program is assumed to be invoked from the root of a Git repository.
- Already staged files must be shown and can be unstaged.
- For the current version, file paths are assumed not to contain spaces.
- Renamed files are not supported in the current version.
- If `git status --porcelain` returns no entries, the view shall be empty.
- Each row shall show the exact output of `git status --porcelain`.
- Each row shall show the Git command that would be written to `yagitui.sh` at the end of the line.
- The currently selected line shall be highlighted.
- The UI shall provide a key legend/help area.
- If `git status --porcelain` fails, the program shall exit and display the Git error message.
- If the program cannot write `yagitui.sh`, it shall exit with an error message.

## Simplified staging model

To simplify the action matrix and reduce ambiguity, the tool shall assume that a file is either fully staged or fully unstaged. Mixed staged/unstaged editing is not supported.

### Supported states under this rule

- `??` = untracked file (possible actions/keys: "a" => "git add", "d" => simply delete file)
- ` M` = modified unstaged tracked file (possible actions/keys: "s" => "git add", "r" => "git restore")
- `M ` = modified staged tracked file (possible actions/keys: "r" => "git restore --staged <file>")
- `A ` = newly added staged file (possible actions/keys: "r" => "git restore --staged <file>")
- ` D` = deleted unstaged tracked file (possible actions/keys: "r" => "git restore <file>")
- `D ` = deleted staged tracked file (possible actions/keys: "r" => "git restore --staged <file>; git restore <file>")

### Unsupported states under this rule

Any porcelain state not listed in "Supported states under this rule" is unsupported and shall cause the program to abort before showing the interactive UI.

This includes at least:

- mixed staged/unstaged states such as `MM`, `AM`, `MD`
- rename states such as `R `, `RM`, `RD`
- copy states such as `C `, `CM`, `CD`
- unmerged/conflict states such as `DD`, `AU`, `UD`, `UA`, `DU`, `AA`, `UU`
- ignored entries such as `!!`

### Required behavior

1. On startup, after parsing `git status --porcelain`, the program shall inspect all returned entries for unsupported states.
2. If any unsupported state is detected, the program shall show an error message and terminate without presenting the interactive file selection UI.
3. The error message shall identify the offending file or files and their status codes.
4. The program shall not generate `yagitui.sh` when unsupported states are present.
