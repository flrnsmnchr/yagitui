// Settings of the Windows console.
#pragma once

void UseUtf8ConsoleOutput();

// Restores the output settings of the console at the end of its lifetime.
// Must be created before any FTXUI screen: FTXUI 5.0.0 leaves a setting behind
// that makes each new line start below the end of the previous one.
class RestoreConsoleOutputMode {
 public:
  RestoreConsoleOutputMode();
  ~RestoreConsoleOutputMode();
  RestoreConsoleOutputMode(const RestoreConsoleOutputMode&) = delete;
  RestoreConsoleOutputMode& operator=(const RestoreConsoleOutputMode&) = delete;

 private:
  unsigned long original_mode_ = 0;
  bool is_console_ = false;
};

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
