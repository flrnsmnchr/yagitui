// Turns the pending actions of files into concrete steps and executes them.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "repository.h"

// One step on one file: either a git command or deleting the file.
struct Operation {
  enum class Kind { GitCommand, DeleteFile };

  Kind kind;
  std::vector<std::string> git_args;  // without the path; empty for DeleteFile
  std::string path;                   // UTF-8, relative to the repository root
};

// Returns nothing if the entry has no pending action.
std::optional<Operation> PlanOperation(const Repository& repository, const FileEntry& entry);

std::vector<Operation> PlanAllOperations(const Repository& repository);

// Executes all pending actions. Stops at the first failure and throws an error
// that names the failed command and how many were executed before it.
void ExecuteAllOperations(const Repository& repository);

// Commits what is staged. If the message is empty, git opens its editor for it.
// Git shows its output, including errors, directly in the terminal.
// Returns false if nothing was committed.
bool Commit(const std::string& message);
