#include <cstdio>
#include <exception>

#include "console.h"
#include "operations.h"
#include "powershell.h"
#include "repository.h"
#include "ui.h"

namespace {

// Documented in README.md.
enum ExitCode {
  kExitCommitted = 0,
  kExitError = 1,
  kExitScriptWritten = 2,
  kExitCancelled = 3,
  kExitExecuted = 4,
};

ExitCode RunYagitui() {
  Repository repository = LoadRepository();
  const UserChoice choice = RunUserInterface(repository);
  switch (choice.outcome) {
    case Outcome::Cancel:
      return kExitCancelled;
    case Outcome::WriteScript:
      WriteScript("yagitui.ps1", repository);
      std::printf("Wrote yagitui.ps1 without executing\n");
      return kExitScriptWritten;
    case Outcome::Execute:
      ExecuteAllOperations(repository);
      return kExitExecuted;
    case Outcome::ExecuteAndCommit:
      ExecuteAllOperations(repository);
      return Commit(choice.commit_message) ? kExitCommitted : kExitError;
  }
  return kExitError;
}

}  // namespace

int main() {
  UseUtf8ConsoleOutput();
  try {
    return RunYagitui();
  } catch (const std::exception& ex) {
    std::fprintf(stderr, "%s\n", ex.what());
    return kExitError;
  }
}
