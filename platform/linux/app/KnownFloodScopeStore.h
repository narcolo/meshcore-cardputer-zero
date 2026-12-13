#pragma once

#include "ChannelMessageScope.h"

#include <string>
#include <vector>

namespace meshcore_linux {

class KnownFloodScopeStore {
 public:
  explicit KnownFloodScopeStore(std::string path = {});
  std::vector<KnownFloodScope> load(std::string& error) const;
  bool save(const std::vector<KnownFloodScope>& scopes, std::string& error) const;
  const std::string& path() const { return path_; }
  static std::string defaultPath();

 private:
  std::string path_;
};

}  // namespace meshcore_linux
