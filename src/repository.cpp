#include "repository.h"

#include <sstream>
#include <stdexcept>
#include <system_error>

namespace fs = std::filesystem;

namespace {

std::string OutputOrThrow(const GitResult& result) {
  if (!result.Succeeded()) {
    throw std::runtime_error(result.ErrorMessage());
  }
  return result.output;
}

// A record is the two character status code, a space and the path.
FileEntry ParseStatusRecord(const std::string& record) {
  constexpr size_t kStatusCodeLength = 2;
  constexpr size_t kPathStart = 3;
  if (record.size() <= kPathStart) {
    throw std::runtime_error("unexpected output of git status: " + record);
  }
  FileEntry entry;
  entry.status_code = record.substr(0, kStatusCodeLength);
  entry.path = record.substr(kPathStart);
  entry.state = ParseStatusCode(entry.status_code);
  return entry;
}

bool ExistsOnDisk(const fs::path& path) {
  // symlink_status also finds links whose target is missing.
  std::error_code ignored;
  return fs::exists(fs::symlink_status(path, ignored));
}

std::vector<FileEntry> LoadEntries(const Repository& repository) {
  // -z separates records with zero bytes and leaves paths unquoted.
  // --no-renames reports a rename as one deleted and one added file.
  const std::string output = OutputOrThrow(repository.Git(
      {"status", "--porcelain=v1", "-z", "--no-renames", "--untracked-files=all"}));

  std::vector<FileEntry> entries;
  std::stringstream records(output);
  std::string record;
  while (std::getline(records, record, '\0')) {
    FileEntry entry = ParseStatusRecord(record);
    entry.exists_on_disk = ExistsOnDisk(repository.AbsolutePath(entry.path));
    entries.push_back(entry);
  }
  return entries;
}

}  // namespace

fs::path Repository::AbsolutePath(const std::string& relative_path) const {
  return fs::u8path(root) / fs::u8path(relative_path);
}

GitResult Repository::Git(const std::vector<std::string>& args) const {
  std::vector<std::string> all_args = {"-C", root, "--literal-pathspecs"};
  all_args.insert(all_args.end(), args.begin(), args.end());
  return RunGit(all_args);
}

Repository LoadRepository() {
  Repository repository;
  repository.root = TrimTrailingNewlines(OutputOrThrow(RunGit({"rev-parse", "--show-toplevel"})));
  repository.has_commits =
      repository.Git({"rev-parse", "--verify", "--quiet", "HEAD"}).Succeeded();
  repository.entries = LoadEntries(repository);
  return repository;
}
