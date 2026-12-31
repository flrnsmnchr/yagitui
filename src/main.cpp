#ifndef _WIN32
#error "yagitui only supports Windows"
#endif

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <ftxui/component/component.hpp>
#include <ftxui/component/component_base.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>

#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
using ftxui::Element;
using ftxui::Event;
using ftxui::Renderer;
using ftxui::ScreenInteractive;
using ftxui::bold;
using ftxui::border;
using ftxui::color;
using ftxui::filler;
using ftxui::focus;
using ftxui::hbox;
using ftxui::inverted;
using ftxui::separator;
using ftxui::text;
using ftxui::vbox;
using ftxui::vscroll_indicator;
using ftxui::yflex;
using ftxui::yframe;

// The exit codes are an interface for wrapper scripts, see README.md.
constexpr int kExitExecutedForCommit = 0;
constexpr int kExitError = 1;
constexpr int kExitScriptWritten = 2;
constexpr int kExitCancelled = 3;
constexpr int kExitExecuted = 4;

// ---------------------------------------------------------------------------
// Running git
// ---------------------------------------------------------------------------

std::wstring ToWide(const std::string& value) {
  if (value.empty()) {
    return {};
  }
  const int length = static_cast<int>(value.size());
  const int size = MultiByteToWideChar(CP_UTF8, 0, value.data(), length, nullptr, 0);
  std::wstring result(static_cast<size_t>(size), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, value.data(), length, result.data(), size);
  return result;
}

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
  HANDLE* Out() { return &handle_; }

 private:
  HANDLE handle_ = nullptr;
};

struct CommandResult {
  DWORD exit_code = 1;
  std::string output;
  std::string error;
};

// Looks only at absolute PATH entries. The current directory is deliberately
// not searched, a repository must not be able to provide its own git.
fs::path FindGit() {
  std::wstring path(GetEnvironmentVariableW(L"PATH", nullptr, 0), L'\0');
  path.resize(GetEnvironmentVariableW(L"PATH", path.data(), static_cast<DWORD>(path.size())));

  std::wstringstream stream(path);
  std::wstring item;
  while (std::getline(stream, item, L';')) {
    if (item.size() >= 2 && item.front() == L'"' && item.back() == L'"') {
      item = item.substr(1, item.size() - 2);
    }
    const fs::path directory(item);
    if (!directory.is_absolute()) {
      continue;
    }
    std::error_code ec;
    const fs::path candidate = directory / L"git.exe";
    if (fs::is_regular_file(candidate, ec)) {
      return candidate;
    }
  }
  throw std::runtime_error("git.exe was not found on PATH");
}

// Quotes one argument the way CommandLineToArgvW and the C runtime parse it.
std::wstring QuoteArgument(const std::wstring& argument) {
  std::wstring result = L"\"";
  size_t backslashes = 0;
  for (wchar_t ch : argument) {
    if (ch == L'\\') {
      ++backslashes;
      continue;
    }
    if (ch == L'"') {
      result.append(backslashes * 2 + 1, L'\\');
    } else {
      result.append(backslashes, L'\\');
    }
    backslashes = 0;
    result += ch;
  }
  result.append(backslashes * 2, L'\\');
  result += L'"';
  return result;
}

std::string ReadAll(HANDLE pipe) {
  std::string result;
  std::array<char, 4096> buffer{};
  DWORD count = 0;
  while (ReadFile(pipe, buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr) &&
         count > 0) {
    result.append(buffer.data(), count);
  }
  return result;
}

// Starts git directly, without a shell, so file names are never interpreted.
CommandResult RunGit(const std::vector<std::string>& args) {
  static const fs::path git = FindGit();

  std::wstring command_line = QuoteArgument(git.wstring());
  for (const auto& arg : args) {
    command_line += L' ' + QuoteArgument(ToWide(arg));
  }

  SECURITY_ATTRIBUTES inheritable{};
  inheritable.nLength = sizeof(inheritable);
  inheritable.bInheritHandle = TRUE;

  Handle out_read, out_write, err_read, err_write;
  if (!CreatePipe(out_read.Out(), out_write.Out(), &inheritable, 0) ||
      !CreatePipe(err_read.Out(), err_write.Out(), &inheritable, 0) ||
      !SetHandleInformation(out_read.Get(), HANDLE_FLAG_INHERIT, 0) ||
      !SetHandleInformation(err_read.Get(), HANDLE_FLAG_INHERIT, 0)) {
    throw std::runtime_error("failed to create pipes for git");
  }
  Handle null_input(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                &inheritable, OPEN_EXISTING, 0, nullptr));

  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  startup.dwFlags = STARTF_USESTDHANDLES;
  startup.hStdInput = null_input.Get();
  startup.hStdOutput = out_write.Get();
  startup.hStdError = err_write.Get();

  PROCESS_INFORMATION info{};
  if (!CreateProcessW(git.c_str(), command_line.data(), nullptr, nullptr, TRUE, 0, nullptr,
                      nullptr, &startup, &info)) {
    throw std::runtime_error("failed to start git (Windows error " +
                             std::to_string(GetLastError()) + ")");
  }
  Handle process(info.hProcess);
  Handle thread(info.hThread);
  out_write.Close();
  err_write.Close();

  // Both pipes are drained at the same time, otherwise git could block.
  CommandResult result;
  std::thread error_reader([&] { result.error = ReadAll(err_read.Get()); });
  result.output = ReadAll(out_read.Get());
  error_reader.join();

  WaitForSingleObject(process.Get(), INFINITE);
  GetExitCodeProcess(process.Get(), &result.exit_code);
  return result;
}

std::string TrimTrailingNewlines(std::string value) {
  while (!value.empty() && (value.back() == '\n' || value.back() == '\r')) {
    value.pop_back();
  }
  return value;
}

std::string GitError(const CommandResult& result) {
  const std::string error = TrimTrailingNewlines(result.error);
  return error.empty() ? "git failed with exit code " + std::to_string(result.exit_code) : error;
}

// ---------------------------------------------------------------------------
// Repository state
// ---------------------------------------------------------------------------

enum class ActionKey {
  None,
  Stage,
  Restore,
  Delete,
};

struct StatusEntry {
  std::string status;
  std::string path;  // UTF-8, relative to the repository root
  bool exists_on_disk = false;
  ActionKey action = ActionKey::None;
};

struct Repository {
  std::string root;  // UTF-8
  bool has_head = false;
  std::vector<StatusEntry> entries;

  fs::path Absolute(const std::string& path) const {
    return fs::u8path(root) / fs::u8path(path);
  }

  // Paths from git status are relative to the root and must be taken
  // literally: "[id].tsx" is a file name, not a pattern.
  CommandResult Git(const std::vector<std::string>& args) const {
    std::vector<std::string> all = {"-C", root, "--literal-pathspecs"};
    all.insert(all.end(), args.begin(), args.end());
    return RunGit(all);
  }
};

Repository LoadRepository() {
  Repository repository;

  const CommandResult root = RunGit({"rev-parse", "--show-toplevel"});
  if (root.exit_code != 0) {
    throw std::runtime_error(GitError(root));
  }
  repository.root = TrimTrailingNewlines(root.output);
  repository.has_head =
      repository.Git({"rev-parse", "--verify", "--quiet", "HEAD"}).exit_code == 0;

  const CommandResult status = repository.Git(
      {"status", "--porcelain=v1", "-z", "--no-renames", "--untracked-files=all"});
  if (status.exit_code != 0) {
    throw std::runtime_error(GitError(status));
  }

  std::stringstream stream(status.output);
  std::string record;
  while (std::getline(stream, record, '\0')) {
    if (record.size() < 4) {
      throw std::runtime_error("invalid porcelain entry: " + record);
    }
    StatusEntry entry;
    entry.status = record.substr(0, 2);
    entry.path = record.substr(3);
    std::error_code ec;
    entry.exists_on_disk =
        fs::exists(fs::symlink_status(repository.Absolute(entry.path), ec));
    repository.entries.push_back(std::move(entry));
  }
  return repository;
}

// ---------------------------------------------------------------------------
// Actions
// ---------------------------------------------------------------------------

bool IsSupportedState(const std::string& status) {
  return status == "??" || status == " M" || status == "M " || status == "A " ||
         status == " D" || status == "D " || status == "MM" || status == "AM";
}

bool IsActionAllowed(const StatusEntry& entry, ActionKey action) {
  const std::string& status = entry.status;
  switch (action) {
    case ActionKey::None:
      return true;
    case ActionKey::Stage:
      return status == "??" || status == " M" || status == " D" || status == "MM" ||
             status == "AM";
    case ActionKey::Restore:
      return status == " M" || status == " D" || status == "M " || status == "A " ||
             status == "D ";
    case ActionKey::Delete:
      // A trailing slash is a directory, i.e. a nested repository.
      return status == "??" && entry.path.back() != '/';
  }
  return false;
}

// True if the action throws away content that git cannot bring back.
bool DiscardsData(const StatusEntry& entry) {
  return entry.action == ActionKey::Delete ||
         (entry.action == ActionKey::Restore && entry.status == " M");
}

// One step to perform: a git command, or deleting the file if git_args is empty.
struct Operation {
  std::vector<std::string> git_args;
  std::string path;
};

std::optional<Operation> BuildOperation(const Repository& repository, const StatusEntry& entry) {
  switch (entry.action) {
    case ActionKey::None:
      return std::nullopt;
    case ActionKey::Stage:
      return Operation{{"add"}, entry.path};
    case ActionKey::Restore:
      if (entry.status == " M" || entry.status == " D") {
        return Operation{{"restore"}, entry.path};
      }
      if (!repository.has_head) {
        return Operation{{"rm", "--cached"}, entry.path};
      }
      // A staged deletion is also restored on disk, but never over a file that
      // is still there (e.g. after "git rm --cached").
      if (entry.status == "D " && !entry.exists_on_disk) {
        return Operation{{"restore", "--staged", "--worktree"}, entry.path};
      }
      return Operation{{"restore", "--staged"}, entry.path};
    case ActionKey::Delete:
      return Operation{{}, entry.path};
  }
  return std::nullopt;
}

std::vector<Operation> BuildOperations(const Repository& repository) {
  std::vector<Operation> operations;
  for (const auto& entry : repository.entries) {
    if (auto operation = BuildOperation(repository, entry)) {
      operations.push_back(std::move(*operation));
    }
  }
  return operations;
}

// ---------------------------------------------------------------------------
// PowerShell rendering (preview and yagitui.ps1)
// ---------------------------------------------------------------------------

std::string QuoteForPowerShell(const std::string& value) {
  std::string result = "'";
  for (size_t i = 0; i < value.size();) {
    // PowerShell also accepts the typographic quotes U+2018 to U+201B as single
    // quotes. In UTF-8 these are E2 80 98 to E2 80 9B.
    size_t length = 1;
    bool is_quote = value[i] == '\'';
    if (value.compare(i, 2, "\xE2\x80") == 0 && i + 2 < value.size()) {
      const auto last = static_cast<unsigned char>(value[i + 2]);
      length = 3;
      is_quote = last >= 0x98 && last <= 0x9B;
    }
    result.append(value, i, length);
    if (is_quote) {
      result.append(value, i, length);
    }
    i += length;
  }
  return result + "'";
}

std::string QuoteForPowerShellIfNeeded(const std::string& value) {
  const bool is_plain =
      value.front() != '-' &&
      value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
                              "0123456789_-./") == std::string::npos;
  return is_plain ? value : QuoteForPowerShell(value);
}

std::string ToPowerShell(const Operation& operation, const std::string& git = "git") {
  const std::string path = QuoteForPowerShellIfNeeded(operation.path);
  if (operation.git_args.empty()) {
    return "Remove-Item -LiteralPath " + path;
  }
  std::string command = git;
  for (const auto& arg : operation.git_args) {
    command += " " + arg;
  }
  return command + " -- " + path;
}

void WriteScript(const fs::path& output_path, const Repository& repository) {
  std::ofstream output(output_path, std::ios::binary | std::ios::trunc);
  // Windows PowerShell 5.1 only reads UTF-8 correctly with a byte order mark.
  output << "\xEF\xBB\xBF"
         << "# Generated by yagitui\n"
         << "$ErrorActionPreference = 'Stop'\n"
         << "Push-Location -LiteralPath " << QuoteForPowerShell(repository.root) << "\n"
         << "try {\n";
  for (const auto& operation : BuildOperations(repository)) {
    output << "  " << ToPowerShell(operation, "git --literal-pathspecs") << "\n";
    if (!operation.git_args.empty()) {
      output << "  if ($LASTEXITCODE -ne 0) { throw \"git failed with exit code "
                "$LASTEXITCODE\" }\n";
    }
  }
  output << "} finally {\n"
         << "  Pop-Location\n"
         << "}\n";
  output.close();
  if (!output) {
    throw std::runtime_error("failed to write " + output_path.u8string());
  }
}

// ---------------------------------------------------------------------------
// Execution
// ---------------------------------------------------------------------------

void Execute(const Repository& repository, const Operation& operation) {
  if (operation.git_args.empty()) {
    std::error_code ec;
    const bool removed = fs::remove(repository.Absolute(operation.path), ec);
    if (ec) {
      throw std::runtime_error("cannot delete the file (Windows error " +
                               std::to_string(ec.value()) + ")");
    }
    if (!removed) {
      throw std::runtime_error("the file no longer exists");
    }
    return;
  }

  std::vector<std::string> args = operation.git_args;
  args.push_back("--");
  args.push_back(operation.path);
  const CommandResult result = repository.Git(args);
  if (result.exit_code != 0) {
    throw std::runtime_error(GitError(result));
  }
}

void ExecuteAll(const Repository& repository) {
  const auto operations = BuildOperations(repository);
  for (size_t i = 0; i < operations.size(); ++i) {
    try {
      Execute(repository, operations[i]);
    } catch (const std::exception& ex) {
      throw std::runtime_error("command failed: " + ToPowerShell(operations[i]) + "\n" +
                               ex.what() + "\n" + std::to_string(i) + " of " +
                               std::to_string(operations.size()) +
                               " commands were executed before the failure");
    }
  }
}

// ---------------------------------------------------------------------------
// User interface
// ---------------------------------------------------------------------------

// Delivers Ctrl+C as a key press while the UI is running, so that it cancels
// right away. As a signal it does not wake up FTXUI's event loop.
class CtrlCAsKey {
 public:
  CtrlCAsKey() : input_(GetStdHandle(STD_INPUT_HANDLE)) {
    if (GetConsoleMode(input_, &mode_)) {
      changed_ = SetConsoleMode(input_, mode_ & ~static_cast<DWORD>(ENABLE_PROCESSED_INPUT)) != 0;
    }
  }
  CtrlCAsKey(const CtrlCAsKey&) = delete;
  CtrlCAsKey& operator=(const CtrlCAsKey&) = delete;
  ~CtrlCAsKey() {
    if (changed_) {
      SetConsoleMode(input_, mode_);
    }
  }

 private:
  HANDLE input_;
  DWORD mode_ = 0;
  bool changed_ = false;
};

// Lets the user assign actions and returns the exit code of the chosen outcome.
// Nothing is executed or written here: the caller does that once the terminal
// is back to normal, so that error messages stay visible.
int RunInteractive(std::vector<StatusEntry>& entries, const Repository& repository) {
  auto screen = ScreenInteractive::Fullscreen();
  int selected = 0;
  // Also applies if FTXUI leaves the loop on its own, e.g. after a signal.
  int outcome = kExitCancelled;
  std::optional<int> awaiting_confirmation;
  const std::string default_message =
      "Enter: execute commands | q: write yagitui.ps1 | Esc: cancel";
  std::string status_message = default_message;

  auto component = Renderer([&] {
    std::vector<Element> rows;
    if (entries.empty()) {
      rows.push_back(text("Working tree is clean.") | color(ftxui::Color::GrayDark));
    }
    for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
      const auto& entry = entries[i];
      const auto operation = BuildOperation(repository, entry);

      std::string command = operation ? ToPowerShell(*operation) : "-";
      auto command_color = operation ? ftxui::Color::Green : ftxui::Color::GrayDark;
      if (!IsSupportedState(entry.status)) {
        command = "(not supported)";
      }

      Element row = hbox({
          text(entry.status + " " + entry.path),
          filler(),
          text(command) | color(command_color),
      });
      if (i == selected) {
        row = row | inverted | focus;
      }
      rows.push_back(row);
    }

    auto help = vbox({
        text("Keys") | bold,
        text("s:     git add                      | r:       restore/unstage      | Esc:   exit without action (lastexitcode 3)"),
        text("d:     delete untracked file        | x:       clear pending action | Enter: execute commands (lastexitcode 4)"),
        text("q:     write yagitui.ps1            | ↑/↓ j/k: move                 | c:     execute commands (lastexitcode 0)"),
    });

    auto message = text(" " + status_message);
    if (awaiting_confirmation) {
      message = message | bold | color(ftxui::Color::Red);
    }

    return vbox({
               text("yagitui") | bold,
               separator(),
               vbox(std::move(rows)) | vscroll_indicator | yframe | border | yflex,
               separator(),
               help | border,
               message,
           }) |
           border;
  });

  auto finish = [&](int result) {
    outcome = result;
    screen.ExitLoopClosure()();
    return true;
  };

  auto request_execution = [&](int result) {
    int discarding = 0;
    for (const auto& entry : entries) {
      discarding += DiscardsData(entry) ? 1 : 0;
    }
    if (discarding == 0) {
      return finish(result);
    }
    awaiting_confirmation = result;
    status_message = "Changes in " + std::to_string(discarding) +
                     " file(s) will be lost permanently. Continue? (y/n)";
    return true;
  };

  auto assign_action = [&](ActionKey action, const std::string& invalid_message) {
    auto& entry = entries[selected];
    if (!IsSupportedState(entry.status)) {
      status_message = "State \"" + entry.status + "\" is not supported, use git directly";
    } else if (!IsActionAllowed(entry, action)) {
      status_message = invalid_message;
    } else {
      entry.action = action;
      status_message = (action == ActionKey::None ? "Cleared action for " : "Action recorded for ") +
                       entry.path;
    }
    return true;
  };

  component |= ftxui::CatchEvent([&](Event event) {
    if (event == Event::Special("\x03")) {  // Ctrl+C
      return finish(kExitCancelled);
    }
    if (awaiting_confirmation) {
      if (event == Event::Character('y')) {
        return finish(*awaiting_confirmation);
      }
      if (event == Event::Character('n') || event == Event::Escape) {
        awaiting_confirmation.reset();
        status_message = default_message;
      }
      return true;
    }

    if (event == Event::Character('q')) {
      return finish(kExitScriptWritten);
    }
    if (event == Event::Escape) {
      return finish(kExitCancelled);
    }
    if (event == Event::Return) {
      return request_execution(kExitExecuted);
    }
    if (event == Event::Character('c')) {
      return request_execution(kExitExecutedForCommit);
    }
    if (entries.empty()) {
      return false;
    }

    if (event == Event::ArrowUp || event == Event::Character('k')) {
      if (selected > 0) {
        --selected;
      }
      return true;
    }
    if (event == Event::ArrowDown || event == Event::Character('j')) {
      if (selected + 1 < static_cast<int>(entries.size())) {
        ++selected;
      }
      return true;
    }
    if (event == Event::Character('s')) {
      return assign_action(ActionKey::Stage, "Key s is only valid for ??,  M,  D, MM and AM");
    }
    if (event == Event::Character('r')) {
      return assign_action(ActionKey::Restore, "Key r is not valid for this state");
    }
    if (event == Event::Character('d')) {
      return assign_action(ActionKey::Delete, "Key d is only valid for untracked files");
    }
    if (event == Event::Character('x')) {
      return assign_action(ActionKey::None, "");
    }
    return false;
  });

  const CtrlCAsKey ctrl_c_as_key;
  screen.Loop(component);
  return outcome;
}

}  // namespace

int main() {
  SetConsoleOutputCP(CP_UTF8);
  try {
    Repository repository = LoadRepository();
    const int outcome = RunInteractive(repository.entries, repository);
    if (outcome == kExitScriptWritten) {
      WriteScript("yagitui.ps1", repository);
      std::printf("Wrote yagitui.ps1 without executing\n");
    } else if (outcome == kExitExecuted || outcome == kExitExecutedForCommit) {
      ExecuteAll(repository);
    }
    return outcome;
  } catch (const std::exception& ex) {
    std::fprintf(stderr, "%s\n", ex.what());
    return kExitError;
  }
}
