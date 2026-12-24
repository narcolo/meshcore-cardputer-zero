#pragma once

#include <set>
#include <string>

namespace meshcore_linux {

struct VisualAlertSettings {
  // Missing preferences retain the existing notification and wake behavior.
  bool popups = true;
  bool wake_screen = true;
  // Entries here mean Off; a missing channel entry follows the global values.
  std::set<std::string> muted_channel_ids;
};

class VisualAlertStore {
 public:
  explicit VisualAlertStore(std::string path = {});
  VisualAlertSettings load(std::string& error) const;
  bool save(const VisualAlertSettings& settings, std::string& error) const;
  const std::string& path() const { return path_; }

 private:
  std::string path_;
};

}  // namespace meshcore_linux
