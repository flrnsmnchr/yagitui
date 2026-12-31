// A changed file as reported by git, and which actions are possible on it.
#pragma once

#include <string>

// "Staged..." means the change is in the index. "...ThenModified" means the file
// was changed again after it was staged.
enum class FileState {
  Untracked,                       // ??
  Modified,                        // " M"
  Deleted,                         // " D"
  StagedModification,              // "M "
  StagedAddition,                  // "A "
  StagedDeletion,                  // "D "
  StagedModificationThenModified,  // MM
  StagedAdditionThenModified,      // AM
  Unsupported,                     // everything else, e.g. merge conflicts
};

enum class Action {
  None,
  Stage,
  Restore,  // undo the change; for staged changes: unstage
  Delete,
};

struct FileEntry {
  std::string status_code;  // the two characters printed by git status
  std::string path;         // UTF-8, relative to the repository root
  FileState state = FileState::Unsupported;
  bool exists_on_disk = false;
  Action pending_action = Action::None;
};

FileState ParseStatusCode(const std::string& status_code);

bool IsActionAllowed(const FileEntry& entry, Action action);

// True if the pending action throws away content that git cannot bring back.
bool DiscardsData(const FileEntry& entry);
