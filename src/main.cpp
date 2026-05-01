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
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
using ftxui::Component;
using ftxui::Element;
using ftxui::Event;
using ftxui::Renderer;
using ftxui::ScreenInteractive;
using ftxui::bold;
using ftxui::border;
using ftxui::color;
using ftxui::filler;
using ftxui::flex;
using ftxui::flexbox;
using ftxui::hbox;
using ftxui::inverted;
using ftxui::separator;
using ftxui::text;
using ftxui::vbox;
using ftxui::xflex;
using ftxui::yflex;

struct CommandResult {
  int exit_code = -1;
  std::string output;
};

CommandResult RunCommand(const std::string& command) {
  CommandResult result;

#ifdef _WIN32
  FILE* pipe = _popen(command.c_str(), "r");
#else
  FILE* pipe = popen(command.c_str(), "r");
#endif
  if (!pipe) {
    throw std::runtime_error("failed to start command: " + command);
  }

  std::array<char, 4096> buffer{};
  while (fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) != nullptr) {
    result.output += buffer.data();
  }

#ifdef _WIN32
  result.exit_code = _pclose(pipe);
#else
  result.exit_code = pclose(pipe);
#endif
  return result;
}

std::string TrimTrailingNewlines(std::string value) {
  while (!value.empty() && (value.back() == '\n' || value.back() == '\r')) {
    value.pop_back();
  }
  return value;
}

bool ContainsWhitespace(const std::string& value) {
  for (char ch : value) {
    if (ch == ' ' || ch == '\t') {
      return true;
    }
  }
  return false;
}

enum class ActionKey {
  None,
  Add,
  Stage,
  Restore,
  Delete,
};

struct StatusEntry {
  std::string raw_line;
  std::string status;
  std::string path;
  ActionKey action = ActionKey::None;
};

std::optional<StatusEntry> ParseLine(const std::string& line) {
  if (line.empty()) {
    return std::nullopt;
  }
  if (line.size() < 4) {
    throw std::runtime_error("invalid porcelain line: " + line);
  }
  StatusEntry entry;
  entry.raw_line = line;
  entry.status = line.substr(0, 2);
  entry.path = line.substr(3);
  return entry;
}

bool IsSupportedState(const std::string& status) {
  return status == "??" || status == " M" || status == "M " ||
         status == "A " || status == " D" || status == "D ";
}

std::vector<StatusEntry> LoadStatusEntries() {
  CommandResult result = RunCommand("git status --porcelain 2>&1");
  if (result.exit_code != 0) {
    throw std::runtime_error(TrimTrailingNewlines(result.output));
  }

  std::vector<StatusEntry> entries;
  std::stringstream stream(result.output);
  std::string line;
  while (std::getline(stream, line)) {
    line = TrimTrailingNewlines(line);
    if (line.empty()) {
      continue;
    }
    auto entry = ParseLine(line);
    if (entry) {
      entries.push_back(std::move(*entry));
    }
  }
  return entries;
}

std::vector<std::string> FindUnsupportedStates(const std::vector<StatusEntry>& entries) {
  std::vector<std::string> errors;
  for (const auto& entry : entries) {
    if (!IsSupportedState(entry.status)) {
      errors.push_back(entry.status + " " + entry.path);
    }
    if (ContainsWhitespace(entry.path)) {
      errors.push_back("path contains whitespace: " + entry.path);
    }
  }
  return errors;
}

bool IsActionAllowed(const StatusEntry& entry, ActionKey action) {
  if (action == ActionKey::None) {
    return true;
  }
  if (entry.status == "??") {
    return action == ActionKey::Add || action == ActionKey::Delete;
  }
  if (entry.status == " M") {
    return action == ActionKey::Stage || action == ActionKey::Restore;
  }
  if (entry.status == "M " || entry.status == "A " || entry.status == " D" ||
      entry.status == "D ") {
    return action == ActionKey::Restore;
  }
  return false;
}

std::string BuildCommand(const StatusEntry& entry) {
  switch (entry.action) {
    case ActionKey::None:
      return "";
    case ActionKey::Add:
      return "git add " + entry.path;
    case ActionKey::Stage:
      return "git add " + entry.path;
    case ActionKey::Restore:
      if (entry.status == " M") {
        return "git restore " + entry.path;
      }
      if (entry.status == "M ") {
        return "git restore --staged " + entry.path;
      }
      if (entry.status == "A ") {
        return "git restore --staged " + entry.path;
      }
      if (entry.status == " D") {
        return "git restore " + entry.path;
      }
      if (entry.status == "D ") {
        return "git restore --staged " + entry.path + " && git restore " + entry.path;
      }
      return "";
    case ActionKey::Delete:
      return "rm " + entry.path;
  }
  return "";
}

std::vector<std::string> BuildScriptLines(const std::vector<StatusEntry>& entries) {
  std::vector<std::string> lines;
  lines.push_back("#!/bin/sh");
  lines.push_back("# Generated by ttgg");
  for (const auto& entry : entries) {
    std::string command = BuildCommand(entry);
    if (!command.empty()) {
      lines.push_back(command);
    }
  }
  return lines;
}

void WriteScript(const fs::path& output_path, const std::vector<StatusEntry>& entries) {
  std::ofstream output(output_path, std::ios::binary | std::ios::trunc);
  if (!output) {
    throw std::runtime_error("failed to write " + output_path.string());
  }

  const auto lines = BuildScriptLines(entries);
  for (const auto& line : lines) {
    output << line << "\n";
  }
  if (!output) {
    throw std::runtime_error("failed to write " + output_path.string());
  }
}

std::string ActionLabel(ActionKey action) {
  switch (action) {
    case ActionKey::None:
      return "none";
    case ActionKey::Add:
      return "a";
    case ActionKey::Stage:
      return "s";
    case ActionKey::Restore:
      return "r";
    case ActionKey::Delete:
      return "d";
  }
  return "?";
}

int RunInteractive(std::vector<StatusEntry> entries) {
  auto screen = ScreenInteractive::TerminalOutput();
  int selected = 0;
  int exit_code = 0;
  std::string status_message = "Enter: write ttgg.sh | q/Esc: quit without writing";

  auto component = Renderer([&] {
    std::vector<Element> rows;
    if (entries.empty()) {
      rows.push_back(text("Working tree is clean.") | color(ftxui::Color::GrayDark));
    } else {
      for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
        const auto& entry = entries[i];
        std::string command = BuildCommand(entry);

        Element row = hbox({
            text(entry.raw_line),
            filler(),
            text(command.empty() ? std::string("-") : command) |
                color(command.empty() ? ftxui::Color::GrayDark : ftxui::Color::Green),
        });

        if (i == selected) {
          row = row | inverted;
        }
        rows.push_back(row);
      }
    }

    auto help = vbox({
        text("Keys") | bold,
        text("Up/Down or j/k: move"),
        text("a: git add for ??"),
        text("s: git add for  M"),
        text("r: restore/unstage for supported states"),
        text("d: delete untracked file"),
        text("x: clear pending action"),
        text("Enter: write ttgg.sh"),
        text("q or Esc: quit"),
    });

    return vbox({
               text("ttgg") | bold,
               separator(),
               vbox(std::move(rows)) | border | yflex,
               separator(),
               help | border,
               text(status_message),
           }) |
           border;
  });

  component |= ftxui::CatchEvent([&](Event event) {
    if (event == Event::ArrowUp || event == Event::Character('k')) {
      if (!entries.empty() && selected > 0) {
        --selected;
      }
      return true;
    }
    if (event == Event::ArrowDown || event == Event::Character('j')) {
      if (!entries.empty() && selected + 1 < static_cast<int>(entries.size())) {
        ++selected;
      }
      return true;
    }
    if (event == Event::Character('q') || event == Event::Escape) {
      status_message = "Exited without writing ttgg.sh";
      exit_code = 0;
      screen.ExitLoopClosure()();
      return true;
    }
    if (event == Event::Return) {
      try {
        WriteScript("ttgg.sh", entries);
        status_message = "Wrote ttgg.sh";
        exit_code = 0;
      } catch (const std::exception& ex) {
        std::fprintf(stderr, "%s\n", ex.what());
        exit_code = 1;
      }
      screen.ExitLoopClosure()();
      return true;
    }
    if (entries.empty()) {
      return false;
    }

    auto assign_action = [&](ActionKey action, const char* invalid_message) {
      auto& entry = entries[selected];
      if (!IsActionAllowed(entry, action)) {
        status_message = invalid_message;
        return true;
      }
      entry.action = action;
      status_message = "Action [" + ActionLabel(action) + "] recorded for " + entry.path;
      return true;
    };

    if (event == Event::Character('a')) {
      return assign_action(ActionKey::Add, "Key a is only valid for ??");
    }
    if (event == Event::Character('s')) {
      return assign_action(ActionKey::Stage, "Key s is only valid for  M");
    }
    if (event == Event::Character('r')) {
      return assign_action(ActionKey::Restore, "Key r is not valid for this state");
    }
    if (event == Event::Character('d')) {
      return assign_action(ActionKey::Delete, "Key d is only valid for ??");
    }
    if (event == Event::Character('x')) {
      entries[selected].action = ActionKey::None;
      status_message = "Cleared action for " + entries[selected].path;
      return true;
    }
    return false;
  });

  screen.Loop(component);
  return exit_code;
}

}  // namespace

int main() {
  try {
    auto entries = LoadStatusEntries();
    auto unsupported = FindUnsupportedStates(entries);
    if (!unsupported.empty()) {
      std::ostringstream error;
      error << "Unsupported git status entries detected:\n";
      for (const auto& item : unsupported) {
        error << "  " << item << "\n";
      }
      throw std::runtime_error(TrimTrailingNewlines(error.str()));
    }
    return RunInteractive(std::move(entries));
  } catch (const std::exception& ex) {
    std::fprintf(stderr, "%s\n", ex.what());
    return 1;
  }
}
