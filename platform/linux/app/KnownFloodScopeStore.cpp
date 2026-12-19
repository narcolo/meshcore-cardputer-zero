#include "KnownFloodScopeStore.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <utility>

namespace meshcore_linux {
namespace {
constexpr char kMagic[] = "MCZFS1";

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

std::string toHex(const std::string& value) {
  static constexpr char digits[] = "0123456789abcdef";
  std::string out;
  out.reserve(value.size() * 2);
  for (unsigned char byte : value) {
    out.push_back(digits[byte >> 4]);
    out.push_back(digits[byte & 15]);
  }
  return out;
}

bool fromHex(const std::string& value, std::string& out) {
  if (value.size() % 2) return false;
  out.clear();
  out.reserve(value.size() / 2);
  for (size_t i = 0; i < value.size(); i += 2) {
    const int hi = hexValue(value[i]);
    const int lo = hexValue(value[i + 1]);
    if (hi < 0 || lo < 0) return false;
    const char byte = static_cast<char>((hi << 4) | lo);
    if (byte == '\0') return false;
    out.push_back(byte);
  }
  return true;
}

bool valid(const KnownFloodScope& scope) {
  return !scope.name.empty() && scope.name.size() <= 30 &&
      scope.name.find('\0') == std::string::npos && scope.key.size() == 16;
}

std::string canonicalName(std::string name) {
  if (!name.empty() && name.front() == '#') name.erase(name.begin());
  return name;
}
}  // namespace

KnownFloodScopeStore::KnownFloodScopeStore(std::string path)
    : path_(std::move(path)) {}

std::string KnownFloodScopeStore::defaultPath() {
  const char* config = std::getenv("XDG_CONFIG_HOME");
  if (config && config[0] == '/')
    return std::string(config) + "/meshcore-cardputer/known-flood-scopes";
  const char* home = std::getenv("HOME");
  if (home && home[0] == '/')
    return std::string(home) + "/.config/meshcore-cardputer/known-flood-scopes";
  return {};
}

std::vector<KnownFloodScope> KnownFloodScopeStore::load(std::string& error) const {
  std::vector<KnownFloodScope> result;
  if (path_.empty()) {
    error.clear(); // In-memory-only mode is used by UI simulation tests.
    return result;
  }
  std::ifstream input(path_);
  if (!input) {
    error.clear(); // A missing file is a normal empty list on first launch.
    return result;
  }
  std::string line;
  if (!std::getline(input, line) || line != kMagic) {
    error = "invalid known Flood scope file header";
    return {};
  }
  while (std::getline(input, line)) {
    const size_t tab = line.find('\t');
    std::string name;
    const std::string key_hex = tab == std::string::npos ? std::string{} : line.substr(0, tab);
    const bool key_is_hex = key_hex.size() == 32 &&
        std::all_of(key_hex.begin(), key_hex.end(), [](char c) { return hexValue(c) >= 0; });
    if (tab == std::string::npos || !key_is_hex ||
        !fromHex(line.substr(tab + 1), name)) {
      error = "invalid known Flood scope record";
      return {};
    }
    KnownFloodScope scope;
    scope.name = canonicalName(std::move(name));
    scope.key.reserve(16);
    for (size_t i = 0; i < 32; i += 2)
      scope.key.push_back(static_cast<uint8_t>((hexValue(key_hex[i]) << 4) | hexValue(key_hex[i + 1])));
    if (!valid(scope)) {
      error = "invalid known Flood scope value";
      return {};
    }
    const auto same_key = std::find_if(result.begin(), result.end(), [&](const KnownFloodScope& previous) {
      return previous.key == scope.key;
    });
    if (same_key != result.end()) continue; // Old `#name` and `name` aliases are one region.
    const auto same_name = std::find_if(result.begin(), result.end(), [&](const KnownFloodScope& previous) {
      return previous.name == scope.name;
    });
    if (same_name != result.end()) {
      error = "duplicate known Flood scope has conflicting keys";
      return {};
    }
    result.push_back(std::move(scope));
  }
  if (!input.eof()) {
    error = "could not read known Flood scope file";
    return {};
  }
  error.clear();
  return result;
}

bool KnownFloodScopeStore::save(const std::vector<KnownFloodScope>& scopes,
                                std::string& error) const {
  if (path_.empty()) { error.clear(); return true; }
  std::vector<KnownFloodScope> unique;
  unique.reserve(scopes.size());
  for (const auto& scope : scopes) {
    KnownFloodScope normalized = scope;
    normalized.name = canonicalName(std::move(normalized.name));
    if (!valid(normalized)) { error = "invalid known Flood scope"; return false; }
    auto found = std::find_if(unique.begin(), unique.end(), [&](const KnownFloodScope& item) {
      return item.key == normalized.key || item.name == normalized.name;
    });
    if (found == unique.end()) unique.push_back(std::move(normalized));
    else if (found->key != normalized.key) {
      error = "duplicate known Flood scope has conflicting keys";
      return false;
    }
  }
  const std::filesystem::path path(path_);
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (ec || ::chmod(path.parent_path().c_str(), 0700) != 0) {
    error = "Cannot create known Flood scope settings directory";
    return false;
  }
  const std::string temporary = path_ + ".tmp";
  {
    std::ofstream output(temporary, std::ios::trunc);
    if (!output || !(output << kMagic << '\n')) {
      error = "Cannot write known Flood scope settings";
      std::filesystem::remove(temporary, ec);
      return false;
    }
    for (const auto& scope : unique) {
      const std::string key(reinterpret_cast<const char*>(scope.key.data()), scope.key.size());
      output << toHex(key) << '\t' << toHex(scope.name) << '\n';
    }
    output.flush();
    if (!output) {
      error = "Cannot write known Flood scope settings";
      std::filesystem::remove(temporary, ec);
      return false;
    }
  }
  if (::chmod(temporary.c_str(), 0600) != 0) {
    error = "Cannot secure known Flood scope settings";
    std::filesystem::remove(temporary, ec);
    return false;
  }
  std::filesystem::rename(temporary, path_, ec);
  if (ec) {
    error = "Cannot save known Flood scope settings";
    std::filesystem::remove(temporary, ec);
    return false;
  }
  error.clear();
  return true;
}

}  // namespace meshcore_linux
