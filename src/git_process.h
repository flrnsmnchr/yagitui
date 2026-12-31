// Runs git and captures what it prints.
#pragma once

#include <string>
#include <vector>

struct GitResult {
  unsigned long exit_code = 1;
  std::string output;
  std::string error;

  bool Succeeded() const { return exit_code == 0; }

  // The message git printed, or a generic one if it printed nothing.
  std::string ErrorMessage() const;
};

// Starts git directly, without a shell, so that file names in `args` are never
// interpreted. All strings are UTF-8. Throws if git cannot be started; a git
// command that fails is reported through the result.
GitResult RunGit(const std::vector<std::string>& args);

std::string TrimTrailingNewlines(std::string value);
