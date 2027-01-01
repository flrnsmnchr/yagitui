#include "ui.h"

#include <algorithm>
#include <chrono>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/loop.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>
#include <string>
#include <thread>
#include <utility>

#include "console.h"
#include "operations.h"
#include "powershell.h"

namespace {

using namespace ftxui;

const Event kCtrlC = Event::Special("\x03");

const char* const kDefaultMessage =
    "Enter: execute commands | c: execute and commit | q: write yagitui.ps1 | Esc: cancel";

// What the keys currently do.
enum class Mode {
  ChoosingActions,
  ConfirmingDataLoss,
  EnteringCommitMessage,
};

bool IsBlank(const std::string& value) {
  return value.find_first_not_of(" \t") == std::string::npos;
}

Component CreateSingleLineInput(std::string* content) {
  InputOption options = InputOption::Default();
  options.multiline = false;
  options.transform = [](InputState state) { return state.element; };  // no special colors
  return Input(content, options);
}

class UserInterface {
 public:
  explicit UserInterface(Repository& repository)
      : repository_(repository),
        screen_(ScreenInteractive::Fullscreen()),
        commit_message_input_(CreateSingleLineInput(&commit_message_)) {}

  UserChoice Run() {
    const Component component =
        Renderer([this] { return Render(); }) |
        CatchEvent([this](const Event& event) { return HandleEvent(event); });

    const CtrlCAsKeyPress ctrl_c_as_key_press;
    RunUntilExit(component);
    return {outcome_, IsBlank(commit_message_) ? "" : commit_message_};
  }

 private:
  // Does the same as screen_.Loop(), which sometimes never returns: FTXUI 5.0.0
  // can miss the signal that its helper threads have ended and then waits for it
  // forever. Checking regularly instead of waiting avoids that.
  void RunUntilExit(const Component& component) {
    constexpr auto kPauseBetweenChecks = std::chrono::milliseconds(10);
    Loop loop(&screen_, component);
    while (!loop.HasQuitted()) {
      loop.RunOnce();
      std::this_thread::sleep_for(kPauseBetweenChecks);
    }
  }

  // --- Rendering -----------------------------------------------------------

  Element Render() const {
    return vbox({
               text("yagitui") | bold,
               separator(),
               RenderEntries() | vscroll_indicator | yframe | border | yflex,
               separator(),
               RenderHelp() | border,
               RenderBottomLines(),
           }) |
           border;
  }

  Element RenderEntries() const {
    if (repository_.entries.empty()) {
      return text("Working tree is clean.") | color(Color::GrayDark);
    }
    Elements rows;
    for (size_t i = 0; i < repository_.entries.size(); ++i) {
      Element row = RenderEntry(repository_.entries[i]);
      if (i == selected_) {
        row = row | inverted | select;  // select makes the list scroll to this row
      }
      rows.push_back(row);
    }
    return vbox(std::move(rows));
  }

  Element RenderEntry(const FileEntry& entry) const {
    return hbox({
        text(entry.status_code + " " + entry.path),
        filler(),
        RenderCommand(entry),
    });
  }

  Element RenderCommand(const FileEntry& entry) const {
    if (entry.state == FileState::Unsupported) {
      return text("(not supported)") | color(Color::GrayDark);
    }
    if (const auto operation = PlanOperation(repository_, entry)) {
      return text(ToPowerShell(*operation)) | color(Color::Green);
    }
    return text("-") | color(Color::GrayDark);
  }

  static Element RenderHelp() {
    // clang-format off
    return vbox({
        text("Keys") | bold,
        text("s:     git add                                  | r:       restore/unstage     "),
        text("d:     delete untracked file                    | x:       clear pending action"),
        text("q:     write yagitui.ps1                        | ↑/↓ j/k: move                "),
    });
    // clang-format on
  }

  Element RenderBottomLines() const {
    switch (mode_) {
      case Mode::ChoosingActions:
        break;
      case Mode::ConfirmingDataLoss:
        return text(" " + message_) | bold | color(Color::Red);
      case Mode::EnteringCommitMessage:
        return RenderCommitMessageInput();
    }
    return text(" " + message_);
  }

  Element RenderCommitMessageInput() const {
    return vbox({
        hbox({text(" Commit message: ") | bold, commit_message_input_->Render()}),
        text(" Enter: execute and commit | empty + Enter: open Git editor | Esc: back to the list"),
    });
  }

  // --- Keys ----------------------------------------------------------------

  // The handlers return true if they used the event, as FTXUI expects.

  bool HandleEvent(const Event& event) {
    if (event == kCtrlC) {
      return ExitWith(Outcome::Cancel);
    }
    switch (mode_) {
      case Mode::ChoosingActions:
        break;
      case Mode::ConfirmingDataLoss:
        return HandleConfirmation(event);
      case Mode::EnteringCommitMessage:
        return HandleCommitMessageInput(event);
    }
    return HandleExitKeys(event) || HandleNavigationKeys(event) || HandleActionKeys(event);
  }

  bool HandleConfirmation(const Event& event) {
    if (event == Event::Character('y')) {
      return ExecuteAfterConfirmation();
    }
    if (event == Event::Character('n') || event == Event::Escape) {
      return ReturnToList();
    }
    return true;  // ignore all other keys until the question is answered
  }

  bool HandleCommitMessageInput(const Event& event) {
    if (event == Event::Return) {
      return ExitWith(Outcome::ExecuteAndCommit);
    }
    if (event == Event::Escape) {
      return ReturnToList();
    }
    commit_message_input_->OnEvent(event);
    return true;
  }

  bool HandleExitKeys(const Event& event) {
    if (event == Event::Escape) {
      return ExitWith(Outcome::Cancel);
    }
    if (event == Event::Character('q')) {
      return ExitWith(Outcome::WriteScript);
    }
    if (event == Event::Return) {
      return RequestExecution(Outcome::Execute);
    }
    if (event == Event::Character('c')) {
      return RequestExecution(Outcome::ExecuteAndCommit);
    }
    return false;
  }

  bool HandleNavigationKeys(const Event& event) {
    if (event == Event::ArrowUp || event == Event::Character('k')) {
      if (selected_ > 0) {
        --selected_;
      }
      return true;
    }
    if (event == Event::ArrowDown || event == Event::Character('j')) {
      if (selected_ + 1 < repository_.entries.size()) {
        ++selected_;
      }
      return true;
    }
    return false;
  }

  bool HandleActionKeys(const Event& event) {
    if (event == Event::Character('s')) {
      return ChooseAction(Action::Stage, "Key s is only valid for ??,  M,  D, MM and AM");
    }
    if (event == Event::Character('r')) {
      return ChooseAction(Action::Restore, "Key r is not valid for this state");
    }
    if (event == Event::Character('d')) {
      return ChooseAction(Action::Delete, "Key d is only valid for untracked files");
    }
    if (event == Event::Character('x')) {
      return ChooseAction(Action::None, "");
    }
    return false;
  }

  // --- Reactions -----------------------------------------------------------

  bool ExitWith(Outcome outcome) {
    outcome_ = outcome;
    screen_.ExitLoopClosure()();
    return true;
  }

  bool ReturnToList() {
    mode_ = Mode::ChoosingActions;
    message_ = kDefaultMessage;
    return true;
  }

  // Asks first if data would be lost.
  bool RequestExecution(Outcome outcome) {
    requested_outcome_ = outcome;
    const auto& entries = repository_.entries;
    const auto files_losing_data = std::count_if(entries.begin(), entries.end(), DiscardsData);
    if (files_losing_data == 0) {
      return ExecuteAfterConfirmation();
    }
    mode_ = Mode::ConfirmingDataLoss;
    message_ = "Changes in " + std::to_string(files_losing_data) +
               " file(s) will be lost permanently. Continue? (y/n)";
    return true;
  }

  bool ExecuteAfterConfirmation() {
    if (requested_outcome_ == Outcome::ExecuteAndCommit) {
      mode_ = Mode::EnteringCommitMessage;
      return true;
    }
    return ExitWith(requested_outcome_);
  }

  bool ChooseAction(Action action, const std::string& message_if_not_allowed) {
    if (repository_.entries.empty()) {
      return true;
    }
    FileEntry& entry = repository_.entries[selected_];
    if (entry.state == FileState::Unsupported) {
      message_ = "State \"" + entry.status_code + "\" is not supported, use git directly";
    } else if (!IsActionAllowed(entry, action)) {
      message_ = message_if_not_allowed;
    } else {
      entry.pending_action = action;
      message_ = (action == Action::None ? "Cleared action for " : "Action recorded for ") +
                 entry.path;
    }
    return true;
  }

  Repository& repository_;
  ScreenInteractive screen_;
  Mode mode_ = Mode::ChoosingActions;
  size_t selected_ = 0;
  std::string message_ = kDefaultMessage;
  std::string commit_message_;
  Component commit_message_input_;
  // What to do once all questions are answered.
  Outcome requested_outcome_ = Outcome::Cancel;
  // Also the result if FTXUI ends the loop on its own, e.g. after a signal.
  Outcome outcome_ = Outcome::Cancel;
};

}  // namespace

UserChoice RunUserInterface(Repository& repository) {
  const RestoreConsoleOutputMode restore_console_output_mode;
  return UserInterface(repository).Run();
}
