#include "VisualAlertStore.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <utility>

namespace meshcore_linux {
namespace {
constexpr char kMagic[] = "MCZVA1";

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool validIdentity(const std::string& value) {
  return value.size() == 64 &&
      std::all_of(value.begin(), value.end(), [](char c) { return hexValue(c) >= 0; });
}

std::string defaultPath() {
  const char* config = std::getenv("XDG_CONFIG_HOME");
  if (config && config[0] == '/') return std::string(config) + "/meshcore-cardputer/visual-alerts";
  const char* home = std::getenv("HOME");
  if (home && home[0] == '/') return std::string(home) + "/.config/meshcore-cardputer/visual-alerts";
  return {};
}

bool parseBool(const std::string& value, bool& result) {
  if (value == "0") { result = false; return true; }
  if (value == "1") { result = true; return true; }
  return false;
}
}  // namespace

VisualAlertStore::VisualAlertStore(std::string path)
    : path_(path.empty() ? defaultPath() : std::move(path)) {}

VisualAlertSettings VisualAlertStore::load(std::string& error) const {
  VisualAlertSettings settings;
  error.clear();
  if (path_.empty()) return settings;
  std::ifstream input(path_);
  if (!input) {
    std::error_code ec;
    if (!std::filesystem::exists(path_, ec) && !ec) return settings;
    error = "cannot read visual alert settings";
    return settings;
  }
  std::string line;
  if (!std::getline(input, line) || line != kMagic || !std::getline(input, line)) {
    error = "invalid visual alert settings header";
    return settings;
  }
  const size_t first_tab = line.find('\t');
  const size_t second_tab = first_tab == std::string::npos
      ? std::string::npos : line.find('\t', first_tab + 1);
  bool popups = true, wake_screen = true;
  if (first_tab != 6 || second_tab == std::string::npos ||
      line.substr(0, first_tab) != "global" ||
      !parseBool(line.substr(first_tab + 1, second_tab - first_tab - 1), popups) ||
      !parseBool(line.substr(second_tab + 1), wake_screen)) {
    error = "invalid visual alert settings values";
    return settings;
  }
  settings.popups = popups;
  settings.wake_screen = wake_screen;
  while (std::getline(input, line)) {
    const size_t tab = line.find('\t');
    if (tab != 3 || line.substr(0, tab) != "off" ||
        !validIdentity(line.substr(tab + 1)) ||
        !settings.muted_channel_ids.insert(line.substr(tab + 1)).second) {
      error = "invalid visual alert channel record";
      return VisualAlertSettings{};
    }
  }
  if (!input.eof()) {
    error = "could not read visual alert settings";
    return VisualAlertSettings{};
  }
  return settings;
}

bool VisualAlertStore::save(const VisualAlertSettings& settings, std::string& error) const {
  if (path_.empty()) {
    error = "HOME/XDG_CONFIG_HOME is unavailable; visual alerts are session-only";
    return false;
  }
  for (const auto& identity : settings.muted_channel_ids) {
    if (!validIdentity(identity)) {
      error = "invalid visual alert channel identity";
      return false;
    }
  }
  const std::filesystem::path path(path_);
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (ec || ::chmod(path.parent_path().c_str(), 0700) != 0) {
    error = "cannot create visual alert settings directory";
    return false;
  }
  const std::string temporary = path_ + ".tmp";
  {
    std::ofstream output(temporary, std::ios::trunc);
    if (!output || !(output << kMagic << '\n' << "global\t"
                    << (settings.popups ? '1' : '0') << '\t'
                    << (settings.wake_screen ? '1' : '0') << '\n')) {
      error = "cannot write visual alert settings";
      std::filesystem::remove(temporary, ec);
      return false;
    }
    for (const auto& identity : settings.muted_channel_ids) output << "off\t" << identity << '\n';
    output.flush();
    if (!output) {
      error = "cannot write visual alert settings";
      std::filesystem::remove(temporary, ec);
      return false;
    }
  }
  if (::chmod(temporary.c_str(), 0600) != 0) {
    error = "cannot secure visual alert settings";
    std::filesystem::remove(temporary, ec);
    return false;
  }
  std::filesystem::rename(temporary, path_, ec);
  if (ec) {
    error = "cannot save visual alert settings";
    std::filesystem::remove(temporary, ec);
    return false;
  }
  error.clear();
  return true;
}

}  // namespace meshcore_linux
