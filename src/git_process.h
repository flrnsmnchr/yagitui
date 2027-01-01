// Runs git.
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

// Both functions start git directly, without a shell, so that file names and
// messages in `args` are never interpreted. All strings are UTF-8. They throw if
// git cannot be started; a git command that fails is reported through the result.

// Captures what git prints. Git cannot ask the user anything.
GitResult RunGit(const std::vector<std::string>& args);

// Lets git use the terminal, e.g. for an editor. Returns its exit code.
unsigned long RunGitInTerminal(const std::vector<std::string>& args);

std::string TrimTrailingNewlines(std::string value);
