#include "operations.h"

#include <filesystem>
#include <stdexcept>
#include <system_error>

#include "powershell.h"

namespace fs = std::filesystem;

namespace {

std::vector<std::string> GitArgsToRestore(const Repository& repository, const FileEntry& entry) {
  const bool is_staged =
      entry.state != FileState::Modified && entry.state != FileState::Deleted;
  if (!is_staged) {
    return {"restore"};
  }
  if (!repository.has_commits) {
    // "git restore --staged" needs a commit to restore from.
    return {"rm", "--cached"};
  }
  // A staged deletion is also undone on disk, but never over a file that is
  // still there, e.g. after "git rm --cached".
  if (entry.state == FileState::StagedDeletion && !entry.exists_on_disk) {
    return {"restore", "--staged", "--worktree"};
  }
  return {"restore", "--staged"};
}

void DeleteFileFromDisk(const fs::path& path) {
  std::error_code error;
  const bool existed = fs::remove(path, error);
  if (error) {
    throw std::runtime_error("cannot delete the file (Windows error " +
                             std::to_string(error.value()) + ")");
  }
  if (!existed) {
    throw std::runtime_error("the file no longer exists");
  }
}

void ExecuteGitCommand(const Repository& repository, const Operation& operation) {
  std::vector<std::string> args = operation.git_args;
  args.push_back("--");  // what follows is a path, even if it starts with a dash
  args.push_back(operation.path);

  const GitResult result = repository.Git(args);
  if (!result.Succeeded()) {
    throw std::runtime_error(result.ErrorMessage());
  }
}

void Execute(const Repository& repository, const Operation& operation) {
  switch (operation.kind) {
    case Operation::Kind::GitCommand:
      ExecuteGitCommand(repository, operation);
      break;
    case Operation::Kind::DeleteFile:
      DeleteFileFromDisk(repository.AbsolutePath(operation.path));
      break;
  }
}

}  // namespace

std::optional<Operation> PlanOperation(const Repository& repository, const FileEntry& entry) {
  switch (entry.pending_action) {
    case Action::None:
      return std::nullopt;
    case Action::Stage:
      return Operation{Operation::Kind::GitCommand, {"add"}, entry.path};
    case Action::Restore:
      return Operation{Operation::Kind::GitCommand, GitArgsToRestore(repository, entry),
                       entry.path};
    case Action::Delete:
      return Operation{Operation::Kind::DeleteFile, {}, entry.path};
  }
  return std::nullopt;
}

std::vector<Operation> PlanAllOperations(const Repository& repository) {
  std::vector<Operation> operations;
  for (const auto& entry : repository.entries) {
    if (const auto operation = PlanOperation(repository, entry)) {
      operations.push_back(*operation);
    }
  }
  return operations;
}

void ExecuteAllOperations(const Repository& repository) {
  const std::vector<Operation> operations = PlanAllOperations(repository);
  size_t executed = 0;
  for (const auto& operation : operations) {
    try {
      Execute(repository, operation);
    } catch (const std::exception& ex) {
      throw std::runtime_error("command failed: " + ToPowerShell(operation) + "\n" + ex.what() +
                               "\n" + std::to_string(executed) + " of " +
                               std::to_string(operations.size()) +
                               " commands were executed before the failure");
    }
    ++executed;
  }
}

bool Commit(const std::string& message) {
  std::vector<std::string> args = {"commit"};
  if (!message.empty()) {
    args.push_back("--message=" + message);
  }
  return RunGitInTerminal(args) == 0;
}
