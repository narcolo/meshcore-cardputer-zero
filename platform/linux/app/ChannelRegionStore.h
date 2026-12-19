#pragma once

#include <map>
#include <string>

namespace meshcore_linux {

// Stores channel-specific outgoing region names keyed by a one-way channel
// identity. The channel secret and the full Companion identity are never
// written to this file.
class ChannelRegionStore {
 public:
  explicit ChannelRegionStore(std::string path = {});
  std::map<std::string, std::string> load(std::string& error) const;
  bool save(const std::map<std::string, std::string>& regions,
            std::string& error) const;
  const std::string& path() const { return path_; }

 private:
  std::string path_;
};

}  // namespace meshcore_linux
