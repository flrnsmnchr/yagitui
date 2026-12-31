#include "file_entry.h"

#include <map>

namespace {

bool CanStage(FileState state) {
  return state == FileState::Untracked || state == FileState::Modified ||
         state == FileState::Deleted || state == FileState::StagedModificationThenModified ||
         state == FileState::StagedAdditionThenModified;
}

bool CanRestore(FileState state) {
  return state == FileState::Modified || state == FileState::Deleted ||
         state == FileState::StagedModification || state == FileState::StagedAddition ||
         state == FileState::StagedDeletion;
}

bool CanDelete(const FileEntry& entry) {
  // Untracked files are listed one by one. Only a nested repository is listed
  // as a directory, with a slash at the end, and must not be deleted.
  const bool is_nested_repository = entry.path.back() == '/';
  return entry.state == FileState::Untracked && !is_nested_repository;
}

}  // namespace

FileState ParseStatusCode(const std::string& status_code) {
  static const std::map<std::string, FileState> states = {
      {"??", FileState::Untracked},
      {" M", FileState::Modified},
      {" D", FileState::Deleted},
      {"M ", FileState::StagedModification},
      {"A ", FileState::StagedAddition},
      {"D ", FileState::StagedDeletion},
      {"MM", FileState::StagedModificationThenModified},
      {"AM", FileState::StagedAdditionThenModified},
  };
  const auto found = states.find(status_code);
  return found == states.end() ? FileState::Unsupported : found->second;
}

bool IsActionAllowed(const FileEntry& entry, Action action) {
  switch (action) {
    case Action::None:
      return true;
    case Action::Stage:
      return CanStage(entry.state);
    case Action::Restore:
      return CanRestore(entry.state);
    case Action::Delete:
      return CanDelete(entry);
  }
  return false;
}

bool DiscardsData(const FileEntry& entry) {
  const bool deletes_file = entry.pending_action == Action::Delete;
  const bool discards_changes =
      entry.pending_action == Action::Restore && entry.state == FileState::Modified;
  return deletes_file || discards_changes;
}
