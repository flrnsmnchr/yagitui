// Runs a console program in an invisible console and presses keys in it.
//
//   console_driver <output file> <program> [key]...
//
// A key is a single character or one of Enter, Esc, Up, Down, Ctrl+C.
// Everything the program shows is written to the output file. The exit code of
// the program is printed to stdout.

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr COORD kConsoleSize = {150, 30};
constexpr char kTextShownWhenReady[] = "Keys";  // headline of yagitui's help area
constexpr DWORD kMaxStartupMs = 5000;
constexpr DWORD kMaxExitMs = 10000;
constexpr DWORD kPauseBetweenKeysMs = 20;

void Check(bool success, const char* what) {
  if (!success) {
    throw std::runtime_error(std::string(what) + " failed, Windows error " +
                             std::to_string(GetLastError()));
  }
}

std::string BytesForKey(const std::wstring& key) {
  static const std::map<std::wstring, std::string> special_keys = {
      {L"Enter", "\r"},   {L"Esc", "\x1b"},    {L"Up", "\x1b[A"},
      {L"Down", "\x1b[B"}, {L"Ctrl+C", "\x03"},
  };
  const auto found = special_keys.find(key);
  if (found != special_keys.end()) {
    return found->second;
  }
  if (key.size() != 1) {
    throw std::runtime_error("unknown key");
  }
  char utf8[4];
  const int length =
      WideCharToMultiByte(CP_UTF8, 0, key.data(), 1, utf8, sizeof(utf8), nullptr, nullptr);
  return std::string(utf8, static_cast<size_t>(length));
}

PROCESS_INFORMATION StartInConsole(const std::wstring& program, HPCON console) {
  SIZE_T size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
  std::vector<char> buffer(size);
  auto* attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer.data());
  Check(InitializeProcThreadAttributeList(attributes, 1, 0, &size), "attribute list");
  Check(UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, console,
                                  sizeof(console), nullptr, nullptr),
        "pseudo console attribute");

  STARTUPINFOEXW startup{};
  startup.StartupInfo.cb = sizeof(startup);
  startup.lpAttributeList = attributes;
  // Without this flag, the program would use our own redirected stdin and stdout.
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;

  std::wstring command_line = L"\"" + program + L"\"";
  PROCESS_INFORMATION process{};
  const BOOL started =
      CreateProcessW(nullptr, command_line.data(), nullptr, nullptr, FALSE,
                     EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &startup.StartupInfo, &process);
  DeleteProcThreadAttributeList(attributes);
  Check(started, "starting the program");
  return process;
}

void WaitUntilReadyOrExited(const std::atomic<bool>& is_ready, HANDLE process) {
  const ULONGLONG deadline = GetTickCount64() + kMaxStartupMs;
  while (!is_ready && GetTickCount64() < deadline) {
    if (WaitForSingleObject(process, 10) == WAIT_OBJECT_0) {
      return;
    }
  }
  Sleep(100);  // let the program finish drawing its first screen
}

DWORD WaitForExit(HANDLE process) {
  if (WaitForSingleObject(process, kMaxExitMs) != WAIT_OBJECT_0) {
    TerminateProcess(process, 1);
    throw std::runtime_error("the program did not exit after the last key");
  }
  DWORD exit_code = 0;
  Check(GetExitCodeProcess(process, &exit_code), "reading the exit code");
  return exit_code;
}

DWORD Run(const std::wstring& output_path, const std::wstring& program,
          const std::vector<std::wstring>& keys) {
  // A missing DLL shall end the program instead of opening a message box.
  SetErrorMode(SEM_FAILCRITICALERRORS);

  HANDLE console_input, key_writer, screen_reader, console_output;
  Check(CreatePipe(&console_input, &key_writer, nullptr, 0), "input pipe");
  Check(CreatePipe(&screen_reader, &console_output, nullptr, 0), "output pipe");

  HPCON console = nullptr;
  Check(SUCCEEDED(CreatePseudoConsole(kConsoleSize, console_input, console_output, 0, &console)),
        "pseudo console");
  CloseHandle(console_input);
  CloseHandle(console_output);

  FILE* output = _wfopen(output_path.c_str(), L"wb");
  Check(output != nullptr, "opening the output file");
  const PROCESS_INFORMATION process = StartInConsole(program, console);

  std::atomic<bool> is_ready{false};
  std::thread screen_recorder([&] {
    std::string shown;
    char buffer[4096];
    DWORD count = 0;
    while (ReadFile(screen_reader, buffer, sizeof(buffer), &count, nullptr) && count > 0) {
      fwrite(buffer, 1, count, output);
      if (!is_ready) {
        shown.append(buffer, count);
        is_ready = shown.find(kTextShownWhenReady) != std::string::npos;
      }
    }
  });

  // Closing the console ends the recorder, also if something goes wrong.
  const auto close_console = [&] {
    ClosePseudoConsole(console);
    screen_recorder.join();
    fclose(output);
  };

  try {
    WaitUntilReadyOrExited(is_ready, process.hProcess);
    for (const auto& key : keys) {
      const std::string bytes = BytesForKey(key);
      DWORD written = 0;
      WriteFile(key_writer, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
      // A longer pause after Esc, otherwise it looks like the start of an arrow key.
      Sleep(key == L"Esc" ? 150 : kPauseBetweenKeysMs);
    }
    const DWORD exit_code = WaitForExit(process.hProcess);
    close_console();
    return exit_code;
  } catch (...) {
    TerminateProcess(process.hProcess, 1);
    close_console();
    throw;
  }
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: console_driver <output file> <program> [key]...\n");
    return 2;
  }
  try {
    const std::vector<std::wstring> keys(argv + 3, argv + argc);
    std::printf("%lu\n", Run(argv[1], argv[2], keys));
    return 0;
  } catch (const std::exception& ex) {
    std::fprintf(stderr, "console_driver: %s\n", ex.what());
    return 1;
  }
}
