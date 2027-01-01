#include "git_process.h"

#include <windows.h>

#include <array>
#include <filesystem>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <thread>

namespace fs = std::filesystem;

namespace {

[[noreturn]] void ThrowWindowsError(const std::string& what) {
  throw std::runtime_error(what + " (Windows error " + std::to_string(GetLastError()) + ")");
}

// Owns a Windows handle and closes it at the end of its lifetime.
class Handle {
 public:
  Handle() = default;
  explicit Handle(HANDLE handle) : handle_(handle) {}
  Handle(const Handle&) = delete;
  Handle& operator=(const Handle&) = delete;
  ~Handle() { Close(); }

  void Close() {
    if (handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE) {
      CloseHandle(handle_);
    }
    handle_ = nullptr;
  }

  HANDLE Get() const { return handle_; }
  HANDLE* Address() { return &handle_; }

 private:
  HANDLE handle_ = nullptr;
};

SECURITY_ATTRIBUTES InheritableByChild() {
  SECURITY_ATTRIBUTES attributes{};
  attributes.nLength = sizeof(attributes);
  attributes.bInheritHandle = TRUE;
  return attributes;
}

// A pipe the child process writes to and we read from.
struct OutputPipe {
  Handle read_end;
  Handle write_end;

  OutputPipe() {
    SECURITY_ATTRIBUTES inheritable = InheritableByChild();
    if (!CreatePipe(read_end.Address(), write_end.Address(), &inheritable, 0) ||
        !SetHandleInformation(read_end.Get(), HANDLE_FLAG_INHERIT, 0)) {
      ThrowWindowsError("failed to create a pipe for git");
    }
  }

  // Returns once every write end is closed, i.e. when the child has exited.
  std::string ReadAll() const {
    std::string result;
    std::array<char, 4096> buffer{};
    DWORD count = 0;
    while (ReadFile(read_end.Get(), buffer.data(), static_cast<DWORD>(buffer.size()), &count,
                    nullptr) &&
           count > 0) {
      result.append(buffer.data(), count);
    }
    return result;
  }
};

std::wstring Utf8ToWide(const std::string& value) {
  if (value.empty()) {
    return {};
  }
  const int length = static_cast<int>(value.size());
  const int wide_length = MultiByteToWideChar(CP_UTF8, 0, value.data(), length, nullptr, 0);
  std::wstring result(static_cast<size_t>(wide_length), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, value.data(), length, result.data(), wide_length);
  return result;
}

std::wstring PathVariable() {
  const DWORD size_with_terminator = GetEnvironmentVariableW(L"PATH", nullptr, 0);
  std::wstring path(size_with_terminator, L'\0');
  const DWORD size = GetEnvironmentVariableW(L"PATH", path.data(), size_with_terminator);
  path.resize(size);
  return path;
}

std::wstring RemoveSurroundingQuotes(const std::wstring& value) {
  const bool is_quoted = value.size() >= 2 && value.front() == L'"' && value.back() == L'"';
  return is_quoted ? value.substr(1, value.size() - 2) : value;
}

// Looks only at absolute PATH entries. The current directory is deliberately
// not searched: a repository must not be able to provide its own git.
fs::path FindGit() {
  std::wstringstream entries(PathVariable());
  std::wstring entry;
  while (std::getline(entries, entry, L';')) {
    const fs::path directory = RemoveSurroundingQuotes(entry);
    const fs::path candidate = directory / L"git.exe";
    std::error_code ignored;
    if (directory.is_absolute() && fs::is_regular_file(candidate, ignored)) {
      return candidate;
    }
  }
  throw std::runtime_error("git.exe was not found on PATH");
}

// Windows passes all arguments as one string, which the started program splits
// again. Its rules: arguments are enclosed in quotes, a quote inside is written
// as \", and backslashes directly before any quote have to be doubled.
std::wstring QuoteArgument(const std::wstring& argument) {
  std::wstring result = L"\"";
  size_t pending_backslashes = 0;
  for (const wchar_t ch : argument) {
    if (ch == L'\\') {
      ++pending_backslashes;
      continue;
    }
    if (ch == L'"') {
      result.append(pending_backslashes * 2, L'\\');
      result += L"\\\"";
    } else {
      result.append(pending_backslashes, L'\\');
      result += ch;
    }
    pending_backslashes = 0;
  }
  result.append(pending_backslashes * 2, L'\\');
  return result + L'"';
}

std::wstring BuildCommandLine(const fs::path& program, const std::vector<std::string>& args) {
  std::wstring command_line = QuoteArgument(program.wstring());
  for (const auto& arg : args) {
    command_line += L' ' + QuoteArgument(Utf8ToWide(arg));
  }
  return command_line;
}

// A started git process.
class GitProcess {
 public:
  GitProcess(const std::vector<std::string>& args, STARTUPINFOW& startup) {
    static const fs::path git = FindGit();
    std::wstring command_line = BuildCommandLine(git, args);

    PROCESS_INFORMATION info{};
    constexpr BOOL kInheritHandles = TRUE;
    if (!CreateProcessW(git.c_str(), command_line.data(), nullptr, nullptr, kInheritHandles, 0,
                        nullptr, nullptr, &startup, &info)) {
      ThrowWindowsError("failed to start git");
    }
    CloseHandle(info.hThread);
    *process_.Address() = info.hProcess;
  }

  unsigned long WaitForExitCode() const {
    DWORD exit_code = 1;
    WaitForSingleObject(process_.Get(), INFINITE);
    GetExitCodeProcess(process_.Get(), &exit_code);
    return exit_code;
  }

 private:
  Handle process_;
};

// While an object of this class exists, Ctrl+C does not end this program. Git
// and its editor still receive it and decide themselves what to do.
class LeaveCtrlCToGit {
 public:
  LeaveCtrlCToGit() { SetConsoleCtrlHandler(IgnoreCtrlC, TRUE); }
  ~LeaveCtrlCToGit() { SetConsoleCtrlHandler(IgnoreCtrlC, FALSE); }
  LeaveCtrlCToGit(const LeaveCtrlCToGit&) = delete;
  LeaveCtrlCToGit& operator=(const LeaveCtrlCToGit&) = delete;

 private:
  static BOOL WINAPI IgnoreCtrlC(DWORD event) { return event == CTRL_C_EVENT; }
};

}  // namespace

std::string GitResult::ErrorMessage() const {
  const std::string message = TrimTrailingNewlines(error);
  return message.empty() ? "git failed with exit code " + std::to_string(exit_code) : message;
}

GitResult RunGit(const std::vector<std::string>& args) {
  OutputPipe output;
  OutputPipe error;
  SECURITY_ATTRIBUTES inheritable = InheritableByChild();
  const Handle empty_input(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                       &inheritable, OPEN_EXISTING, 0, nullptr));

  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  startup.dwFlags = STARTF_USESTDHANDLES;
  startup.hStdInput = empty_input.Get();
  startup.hStdOutput = output.write_end.Get();
  startup.hStdError = error.write_end.Get();

  const GitProcess process(args, startup);

  // Only git may hold the write ends now, otherwise ReadAll would never return.
  output.write_end.Close();
  error.write_end.Close();

  // Read both pipes at the same time: git blocks as soon as one of them is full.
  GitResult result;
  std::thread error_reader([&] { result.error = error.ReadAll(); });
  result.output = output.ReadAll();
  error_reader.join();

  result.exit_code = process.WaitForExitCode();
  return result;
}

unsigned long RunGitInTerminal(const std::vector<std::string>& args) {
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);

  const LeaveCtrlCToGit leave_ctrl_c_to_git;
  return GitProcess(args, startup).WaitForExitCode();
}

std::string TrimTrailingNewlines(std::string value) {
  while (!value.empty() && (value.back() == '\n' || value.back() == '\r')) {
    value.pop_back();
  }
  return value;
}
