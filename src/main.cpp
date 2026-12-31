#include <cstdio>
#include <exception>

#include "console.h"
#include "operations.h"
#include "powershell.h"
#include "repository.h"
#include "ui.h"

namespace {

// Wrapper scripts rely on these values, see README.md.
enum ExitCode {
  kExitExecutedForCommit = 0,
  kExitError = 1,
  kExitScriptWritten = 2,
  kExitCancelled = 3,
  kExitExecuted = 4,
};

ExitCode RunYagitui() {
  Repository repository = LoadRepository();
  switch (RunUserInterface(repository)) {
    case Outcome::Cancel:
      return kExitCancelled;
    case Outcome::WriteScript:
      WriteScript("yagitui.ps1", repository);
      std::printf("Wrote yagitui.ps1 without executing\n");
      return kExitScriptWritten;
    case Outcome::Execute:
      ExecuteAllOperations(repository);
      return kExitExecuted;
    case Outcome::ExecuteForCommit:
      ExecuteAllOperations(repository);
      return kExitExecutedForCommit;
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
