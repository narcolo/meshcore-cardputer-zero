#pragma once

#include <cstdint>
#include <string>

namespace meshcore_linux::audio {

enum class IncomingSoundMode : uint8_t { AllMessages = 0, DirectMessagesOnly = 1, Off = 2 };

class IncomingChimeSettingsStore {
public:
  explicit IncomingChimeSettingsStore(std::string path = {});
  IncomingSoundMode load(std::string& error) const;
  bool save(IncomingSoundMode mode, std::string& error) const;
  const std::string& path() const { return path_; }

private:
  std::string path_;
};

} // namespace meshcore_linux::audio
