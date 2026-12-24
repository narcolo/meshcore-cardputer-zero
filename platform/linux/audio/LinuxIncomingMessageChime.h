#pragma once

#include "ChisperC7.h"
#include "IncomingChimeSettings.h"

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace meshcore_linux::audio {

class LinuxIncomingMessageChime {
public:
  explicit LinuxIncomingMessageChime(std::string settings_path = {},
                                     std::function<void()> playback_for_test = {});
  ~LinuxIncomingMessageChime();
  LinuxIncomingMessageChime(const LinuxIncomingMessageChime&) = delete;
  LinuxIncomingMessageChime& operator=(const LinuxIncomingMessageChime&) = delete;

  // Safe to call during setup. Failure disables audio only; it never prevents
  // the Companion/radio from starting.
  bool start();
  void stop();
  void onQueued(bool direct_message, uint8_t text_type) noexcept;

private:
  void workerMain();
  void playPcm();

  std::function<void()> playback_for_test_;
  IncomingChimeSettingsStore settings_store_;
  std::vector<int16_t> pcm_;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::thread worker_;
  bool started_ = false;
  bool stopping_ = false;
  bool pending_ = false;
  bool playing_ = false;
  bool pending_channel_ = false;
  bool pending_direct_ = false;
};

} // namespace meshcore_linux::audio
