#include "ChannelRegionStore.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <utility>

namespace meshcore_linux {
namespace {
constexpr char kMagic[] = "MCZCR1";

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

std::string toHex(const std::string& value) {
  static constexpr char digits[] = "0123456789abcdef";
  std::string result;
  result.reserve(value.size() * 2);
  for (unsigned char byte : value) {
    result.push_back(digits[byte >> 4]);
    result.push_back(digits[byte & 15]);
  }
  return result;
}

bool fromHex(const std::string& value, std::string& result) {
  if (value.size() % 2 != 0) return false;
  result.clear();
  result.reserve(value.size() / 2);
  for (size_t i = 0; i < value.size(); i += 2) {
    const int hi = hexValue(value[i]);
    const int lo = hexValue(value[i + 1]);
    if (hi < 0 || lo < 0) return false;
    const char byte = static_cast<char>((hi << 4) | lo);
    if (byte == '\0') return false;
    result.push_back(byte);
  }
  return true;
}

bool validIdentity(const std::string& identity) {
  return identity.size() == 64 &&
      std::all_of(identity.begin(), identity.end(), [](char c) { return hexValue(c) >= 0; });
}

bool validRegion(const std::string& region) {
  return !region.empty() && region.size() <= 30 && region.find('\0') == std::string::npos;
}
}  // namespace

ChannelRegionStore::ChannelRegionStore(std::string path) : path_(std::move(path)) {}

std::map<std::string, std::string> ChannelRegionStore::load(std::string& error) const {
  std::map<std::string, std::string> result;
  if (path_.empty()) {
    error.clear();
    return result;
  }
  std::ifstream input(path_);
  if (!input) {
    error.clear();
    return result;
  }
  std::string line;
  if (!std::getline(input, line) || line != kMagic) {
    error = "invalid channel region settings header";
    return {};
  }
  while (std::getline(input, line)) {
    const size_t tab = line.find('\t');
    std::string region;
    if (tab == std::string::npos || !validIdentity(line.substr(0, tab)) ||
        !fromHex(line.substr(tab + 1), region) || !validRegion(region) ||
        !result.emplace(line.substr(0, tab), std::move(region)).second) {
      error = "invalid channel region settings record";
      return {};
    }
  }
  if (!input.eof()) {
    error = "could not read channel region settings";
    return {};
  }
  error.clear();
  return result;
}

bool ChannelRegionStore::save(const std::map<std::string, std::string>& regions,
                              std::string& error) const {
  if (path_.empty()) {
    error.clear();
    return true;
  }
  for (const auto& [identity, region] : regions) {
    if (!validIdentity(identity) || !validRegion(region)) {
      error = "invalid channel region setting";
      return false;
    }
  }
  const std::filesystem::path path(path_);
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (ec || ::chmod(path.parent_path().c_str(), 0700) != 0) {
    error = "cannot create channel region settings directory";
    return false;
  }
  const std::string temporary = path_ + ".tmp";
  {
    std::ofstream output(temporary, std::ios::trunc);
    if (!output || !(output << kMagic << '\n')) {
      error = "cannot write channel region settings";
      std::filesystem::remove(temporary, ec);
      return false;
    }
    for (const auto& [identity, region] : regions)
      output << identity << '\t' << toHex(region) << '\n';
    output.flush();
    if (!output) {
      error = "cannot write channel region settings";
      std::filesystem::remove(temporary, ec);
      return false;
    }
  }
  if (::chmod(temporary.c_str(), 0600) != 0) {
    error = "cannot secure channel region settings";
    std::filesystem::remove(temporary, ec);
    return false;
  }
  std::filesystem::rename(temporary, path_, ec);
  if (ec) {
    error = "cannot save channel region settings";
    std::filesystem::remove(temporary, ec);
    return false;
  }
  error.clear();
  return true;
}

}  // namespace meshcore_linux
