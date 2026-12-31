#include "console.h"

#include <windows.h>

void UseUtf8ConsoleOutput() { SetConsoleOutputCP(CP_UTF8); }

CtrlCAsKeyPress::CtrlCAsKeyPress() {
  const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
  if (!GetConsoleMode(input, &original_mode_)) {
    return;  // the input is not a console
  }
  const DWORD turns_ctrl_c_into_signal = ENABLE_PROCESSED_INPUT;
  must_restore_mode_ = SetConsoleMode(input, original_mode_ & ~turns_ctrl_c_into_signal) != 0;
}

CtrlCAsKeyPress::~CtrlCAsKeyPress() {
  if (must_restore_mode_) {
    SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), original_mode_);
  }
}
