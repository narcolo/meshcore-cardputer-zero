#include "IncomingChimeSettings.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <utility>

namespace meshcore_linux::audio {
namespace {
constexpr char kMagic[] = "MCZCS1";

std::string defaultPath() {
  const char* config = std::getenv("XDG_CONFIG_HOME");
  if (config && config[0] == '/')
    return std::string(config) + "/meshcore-cardputer/incoming-sound-mode";
  const char* home = std::getenv("HOME");
  if (home && home[0] == '/')
    return std::string(home) + "/.config/meshcore-cardputer/incoming-sound-mode";
  return {};
}

bool validMode(IncomingSoundMode mode) {
  return mode == IncomingSoundMode::AllMessages ||
      mode == IncomingSoundMode::DirectMessagesOnly || mode == IncomingSoundMode::Off;
}
} // namespace

IncomingChimeSettingsStore::IncomingChimeSettingsStore(std::string path)
    : path_(path.empty() ? defaultPath() : std::move(path)) {}

IncomingSoundMode IncomingChimeSettingsStore::load(std::string& error) const {
  error.clear();
  if (path_.empty()) return IncomingSoundMode::AllMessages;
  std::ifstream input(path_);
  if (!input) {
    std::error_code ec;
    if (!std::filesystem::exists(path_, ec) && !ec) return IncomingSoundMode::AllMessages;
    error = "cannot read incoming chime settings";
    return IncomingSoundMode::AllMessages;
  }
  std::string magic, value, extra;
  if (!std::getline(input, magic) || magic != kMagic || !std::getline(input, value) ||
      (input >> extra)) {
    error = "invalid incoming chime settings";
    return IncomingSoundMode::AllMessages;
  }
  if (value == "all") return IncomingSoundMode::AllMessages;
  if (value == "direct") return IncomingSoundMode::DirectMessagesOnly;
  if (value == "off") return IncomingSoundMode::Off;
  error = "invalid incoming chime mode";
  return IncomingSoundMode::AllMessages;
}

bool IncomingChimeSettingsStore::save(IncomingSoundMode mode, std::string& error) const {
  if (path_.empty()) {
    error = "HOME/XDG_CONFIG_HOME is unavailable; sound preference is not persistent";
    return false;
  }
  if (!validMode(mode)) {
    error = "invalid incoming chime mode";
    return false;
  }
  const std::filesystem::path path(path_);
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (ec || ::chmod(path.parent_path().c_str(), 0700) != 0) {
    error = "cannot create incoming chime settings directory";
    return false;
  }
  const std::string temporary = path_ + ".tmp";
  const char* value = mode == IncomingSoundMode::AllMessages ? "all" :
      mode == IncomingSoundMode::DirectMessagesOnly ? "direct" : "off";
  {
    std::ofstream output(temporary, std::ios::trunc);
    if (!output || !(output << kMagic << '\n' << value << '\n')) {
      error = "cannot write incoming chime settings";
      std::filesystem::remove(temporary, ec);
      return false;
    }
    output.flush();
    if (!output) {
      error = "cannot write incoming chime settings";
      std::filesystem::remove(temporary, ec);
      return false;
    }
  }
  if (::chmod(temporary.c_str(), 0600) != 0) {
    error = "cannot secure incoming chime settings";
    std::filesystem::remove(temporary, ec);
    return false;
  }
  std::filesystem::rename(temporary, path_, ec);
  if (ec) {
    error = "cannot save incoming chime settings";
    std::filesystem::remove(temporary, ec);
    return false;
  }
  error.clear();
  return true;
}

} // namespace meshcore_linux::audio
