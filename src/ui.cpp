#include "ui.h"

#include <algorithm>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>
#include <optional>
#include <string>
#include <utility>

#include "console.h"
#include "operations.h"
#include "powershell.h"

namespace {

using namespace ftxui;

const Event kCtrlC = Event::Special("\x03");

const char* const kDefaultMessage = "Enter: execute commands | q: write yagitui.ps1 | Esc: cancel";

class UserInterface {
 public:
  explicit UserInterface(Repository& repository)
      : repository_(repository), screen_(ScreenInteractive::Fullscreen()) {}

  Outcome Run() {
    const Component component =
        Renderer([this] { return Render(); }) |
        CatchEvent([this](const Event& event) { return HandleEvent(event); });

    const CtrlCAsKeyPress ctrl_c_as_key_press;
    screen_.Loop(component);
    return outcome_;
  }

 private:
  // --- Rendering -----------------------------------------------------------

  Element Render() const {
    return vbox({
               text("yagitui") | bold,
               separator(),
               RenderEntries() | vscroll_indicator | yframe | border | yflex,
               separator(),
               RenderHelp() | border,
               RenderMessage(),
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
        row = row | inverted | focus;  // focus makes the list scroll to this row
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
        text("s:     git add                      | r:       restore/unstage      | Esc:   exit without action (lastexitcode 3)"),
        text("d:     delete untracked file        | x:       clear pending action | Enter: execute commands (lastexitcode 4)"),
        text("q:     write yagitui.ps1            | ↑/↓ j/k: move                 | c:     execute commands (lastexitcode 0)"),
    });
    // clang-format on
  }

  Element RenderMessage() const {
    const Element message = text(" " + message_);
    return IsAskingForConfirmation() ? message | bold | color(Color::Red) : message;
  }

  // --- Keys ----------------------------------------------------------------

  // The handlers return true if they used the event, as FTXUI expects.

  bool HandleEvent(const Event& event) {
    if (event == kCtrlC) {
      return ExitWith(Outcome::Cancel);
    }
    if (IsAskingForConfirmation()) {
      return HandleConfirmation(event);
    }
    return HandleExitKeys(event) || HandleNavigationKeys(event) || HandleActionKeys(event);
  }

  bool HandleConfirmation(const Event& event) {
    if (event == Event::Character('y')) {
      return ExitWith(*outcome_to_confirm_);
    }
    if (event == Event::Character('n') || event == Event::Escape) {
      outcome_to_confirm_.reset();
      message_ = kDefaultMessage;
    }
    return true;  // ignore all other keys until the question is answered
  }

  bool HandleExitKeys(const Event& event) {
    if (event == Event::Escape) {
      return ExitWith(Outcome::Cancel);
    }
    if (event == Event::Character('q')) {
      return ExitWith(Outcome::WriteScript);
    }
    if (event == Event::Return) {
      return ExitWithExecution(Outcome::Execute);
    }
    if (event == Event::Character('c')) {
      return ExitWithExecution(Outcome::ExecuteForCommit);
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

  // Asks first if data would be lost.
  bool ExitWithExecution(Outcome outcome) {
    const auto& entries = repository_.entries;
    const auto files_losing_data = std::count_if(entries.begin(), entries.end(), DiscardsData);
    if (files_losing_data == 0) {
      return ExitWith(outcome);
    }
    outcome_to_confirm_ = outcome;
    message_ = "Changes in " + std::to_string(files_losing_data) +
               " file(s) will be lost permanently. Continue? (y/n)";
    return true;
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

  bool IsAskingForConfirmation() const { return outcome_to_confirm_.has_value(); }

  Repository& repository_;
  ScreenInteractive screen_;
  size_t selected_ = 0;
  std::string message_ = kDefaultMessage;
  std::optional<Outcome> outcome_to_confirm_;
  // Also the result if FTXUI ends the loop on its own, e.g. after a signal.
  Outcome outcome_ = Outcome::Cancel;
};

}  // namespace

Outcome RunUserInterface(Repository& repository) { return UserInterface(repository).Run(); }
