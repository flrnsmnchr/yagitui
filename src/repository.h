// The git repository around the current directory and its changed files.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "file_entry.h"
#include "git_process.h"

struct Repository {
  std::string root;          // UTF-8, absolute
  bool has_commits = false;  // false right after "git init"
  std::vector<FileEntry> entries;

  std::filesystem::path AbsolutePath(const std::string& relative_path) const;

  // Runs git in the repository root, because the paths of the entries are
  // relative to it. Paths are taken literally: "[id].tsx" is a file name here,
  // not a pattern that also matches "i.tsx".
  GitResult Git(const std::vector<std::string>& args) const;
};

// Throws if the current directory is not inside a git working tree.
Repository LoadRepository();
