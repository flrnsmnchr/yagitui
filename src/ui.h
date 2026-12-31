// The fullscreen user interface.
#pragma once

#include "repository.h"

// How the user left the user interface.
enum class Outcome {
  Cancel,
  WriteScript,
  Execute,
  ExecuteForCommit,
};

// Lets the user choose a pending action for each entry of the repository.
//
// Nothing is executed or written here. The caller does that according to the
// outcome, when the terminal is back to normal and can show error messages.
Outcome RunUserInterface(Repository& repository);
