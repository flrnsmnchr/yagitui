// Shows operations as PowerShell commands, for the preview and for yagitui.ps1.
#pragma once

#include <filesystem>
#include <string>

#include "operations.h"

// `git` is the start of a git command and may include global git options.
std::string ToPowerShell(const Operation& operation, const std::string& git = "git");

// Writes all pending actions as a script that stops at the first failure.
void WriteScript(const std::filesystem::path& output_path, const Repository& repository);
