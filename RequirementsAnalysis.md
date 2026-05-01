## Requirements

- Platform and stack are defined: C++, `FTXUI`, Windows 11, `MinGW64`, `g++`, `CMake`.
- The app runs inside a Git working tree and parses `git status --porcelain`.
- The UI is keyboard-driven and file-oriented.
- The user can mark files for `stage`, `discard`, `delete`, and also `unstage`.
- A file can have only one selected action at a time.
- The tool supports two modes chosen at startup:
  - write generated commands to a file
  - execute generated commands directly
- Direct execution requires confirmation; writing commands to a file does not.
- Only files should be shown.
- Already staged files must be shown and can be unstaged.
- Paths with spaces must be supported.
- The tool must support at least untracked, modified, deleted, and renamed entries.

## Simplified staging model

To simplify the action matrix and reduce ambiguity, the tool shall assume that a file is either fully staged or fully unstaged. Mixed staged/unstaged editing is not supported.

### Supported states under this rule

- `??` = untracked file (possible actions/keys: "a" => "git add", "d" => simply delete file)
- ` M` = modified unstaged tracked file (possible actions/keys: "s" => "git add", "r" => "git restore")
- `M ` = modified staged tracked file (possible actions/keys: "r" => "git restore --staged <file>")
- `A ` = newly added staged file (possible actions/keys: "r" => "git restore --staged <file>")
- ` D` = deleted unstaged tracked file (possible actions/keys: "r" => "git restore <file>")
- `D ` = deleted staged tracked file (possible actions/keys: "r" => "git restore --staged <file>; git restore <file>")
- `R ` = renamed staged file (possible actions/keys: "r" => "git restore --staged <newname> ; git restore <newname>")

### Required behavior

1. On startup, after parsing `git status --porcelain`, the program shall inspect all returned entries for unsupported states.
2. If any unsupported mixed state is detected, the program shall show an error message and terminate without presenting the interactive file selection UI.
3. The error message shall identify the offending file or files and their status codes.
4. The program shall not generate command output and shall not execute Git commands when unsupported mixed states are present.

## Review findings

### Inconsistencies

2. The high-level requirements say a file can have at most one selected action, but the supported-state lines describe only direct key-to-command mappings. It is unclear whether pressing a key assigns a pending action for later execution or executes an action immediately. That is a behavioral inconsistency with the earlier "confirm and exit" flow.

Clarification: Pressing a key does not mean executing the action. It means recording the action for later execution (or writing to file)

3. The supported-state lines use keys `a`, `s`, and `r`, but the semantic action names are `stage`, `discard`, `delete`, and `unstage`. The mapping between key names and action names is incomplete and inconsistent.

Clarification: Ignore that for now

4. For staged states such as `M ` and `A `, key `r` maps to `git restore --staged <file>`. That is semantically an `unstage` action, not a `discard` action. The document currently mixes the concepts `restore`, `discard`, and `unstage`.

Clarification: We go with unstage.

5. The requirement says the tool must support renamed entries, but `R ` is treated as if `<newname>` alone is sufficient. In porcelain output, a rename contains old and new path information, so the current requirement is underspecified and potentially inconsistent with the actual input format.

Clarification: We ignore Rename for now

6. The requirement says only files should be shown, but renamed entries inherently describe a path transition from old path to new path. The display model for that case is not consistent with the simple "one file path" assumption.

Clarification: We ignore Rename for now

### Missing information

1. The unsupported-state list is missing. The required behavior refers to "unsupported states", but the document does not enumerate them anymore. The program cannot implement detection without an explicit list.

Clarification: Check for all states in "Supported states under this rule". If a state is detected that is not supported it will get rejected.

2. The action matrix is incomplete. There is no definition for:
   - `delete` on any supported state
   - `discard` on `M `
   - `discard` on `A `
   - `unstage` as an explicitly named action on each staged state

Clarification: We drop the terms "delete/discard/unstage...". We simply go with the keystrokes.

3. The startup mode selection is still unspecified. The document says the mode is chosen at startup, but not whether that means:
   - command-line arguments
   - an initial TUI screen
   - both

Clarification: A cmdline option "--dry-run" means don't execute immediately.

4. The command-file output is still unspecified. Missing details include:
   - output filename
   - output location
   - overwrite behavior
   - whether the file is plain text or directly executable as a Windows script

Clarification: The output file shall be called "ttgg.sh"

5. Confirmation behavior is incomplete. The document states that direct execution requires confirmation, but it does not define:
   - whether confirmation is once for the whole batch or once per action
   - what information is shown in the confirmation dialog
   - whether destructive actions are highlighted separately

6. The no-changes case is not specified. If `git status --porcelain` returns no entries, the expected UI or termination behavior is undefined.

7. Repository scope is not specified. If the tool is started in a subdirectory of a Git repository, it is not defined whether it should operate on the whole repository or only on paths under the current directory.

8. Parsing details are missing for renamed entries. `git status --porcelain` can report rename source and target paths, but the required parsing and display format are not defined.

9. Path quoting/escaping rules are not specified. The document says paths with spaces must be supported, but it does not define how generated Git commands quote or escape such paths on Windows.

10. Unsupported conflict states are not addressed explicitly. Since the app aborts on unsupported states, it should say whether unmerged/conflicted states such as `UU`, `AA`, `DD`, `AU`, `UA`, `DU`, and `UD` are included in the abort condition.

11. Copy states are not addressed explicitly. It is not stated whether `C ` and related states are unsupported and should trigger abort.

12. The display requirements are incomplete. The current document does not define:
   - how Git status is shown per row
   - how selected action is shown per row
   - the key legend/help area
   - the current focus/selection behavior in the TUI

13. The execution result behavior is missing. Earlier versions said the tool should show success or failure for each command during direct execution, but that requirement is no longer present.

14. Error handling is incomplete for Git command failures. The document does not specify what happens if:
   - `git status --porcelain` fails
   - a generated `git restore` or `git add` command fails
   - only some commands in a batch succeed

15. The requirement for "already staged files must be shown and can be unstaged" is only partially implemented. The document does not say whether staged deletions and staged renames are also considered "already staged files" for this rule, although the table implies they are.

16. The current table does not define whether action availability should be prevented in the UI or only validated when exiting. That affects both interaction design and error handling.
