// Settings of the Windows console.
#pragma once

void UseUtf8ConsoleOutput();

// While an object of this class exists, Ctrl+C arrives as an ordinary key press.
// FTXUI needs this to react right away: Windows normally sends a signal instead,
// which does not wake up FTXUI's event loop.
class CtrlCAsKeyPress {
 public:
  CtrlCAsKeyPress();
  ~CtrlCAsKeyPress();
  CtrlCAsKeyPress(const CtrlCAsKeyPress&) = delete;
  CtrlCAsKeyPress& operator=(const CtrlCAsKeyPress&) = delete;

 private:
  unsigned long original_mode_ = 0;
  bool must_restore_mode_ = false;
};
