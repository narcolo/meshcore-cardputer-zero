#include "platform/linux/audio/IncomingChimeSettings.h"
#include "platform/linux/audio/LinuxIncomingMessageChime.h"
#include "helpers/TxtDataHelpers.h"

#include <atomic>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <thread>
#include <unistd.h>

using meshcore_linux::audio::IncomingChimeSettingsStore;
using meshcore_linux::audio::IncomingSoundMode;
using meshcore_linux::audio::LinuxIncomingMessageChime;
using namespace std::chrono_literals;

static void expectCount(const std::atomic<int>& count, int expected) {
  std::this_thread::sleep_for(110ms);
  assert(count.load() == expected);
}

int main() {
  const auto root = std::filesystem::temp_directory_path() /
      ("mcz-incoming-sound-test-" + std::to_string(::getpid()));
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root);
  const std::string settings_path = (root / "incoming-sound-mode").string();
  IncomingChimeSettingsStore store(settings_path);
  std::string error;
  assert(store.load(error) == IncomingSoundMode::AllMessages); // Missing setting is legacy behavior.
  assert(error.empty());

  std::atomic<int> plays{0};
  // This one Companion-like chime worker stays alive as the GUI would change its file.
  LinuxIncomingMessageChime chime(settings_path, [&] { ++plays; });
  assert(chime.start());
  auto setMode = [&](IncomingSoundMode mode) { assert(store.save(mode, error)); };

  setMode(IncomingSoundMode::AllMessages);
  chime.onQueued(false, TXT_TYPE_PLAIN);
  expectCount(plays, 1);
  chime.onQueued(true, TXT_TYPE_PLAIN);
  expectCount(plays, 2);

  setMode(IncomingSoundMode::DirectMessagesOnly);
  chime.onQueued(false, TXT_TYPE_PLAIN);
  expectCount(plays, 2);
  chime.onQueued(true, TXT_TYPE_PLAIN);
  expectCount(plays, 3);
  // A private channel is still a channel queue item, not a Direct message.
  chime.onQueued(false, TXT_TYPE_PLAIN);
  expectCount(plays, 3);

  setMode(IncomingSoundMode::Off);
  chime.onQueued(false, TXT_TYPE_PLAIN);
  expectCount(plays, 3);
  chime.onQueued(true, TXT_TYPE_SIGNED_PLAIN);
  expectCount(plays, 3);
  // Preserve the existing filtering of CLI/system and other non-user DM types.
  chime.onQueued(true, TXT_TYPE_CLI_DATA); // Not user-authored plain text.
  expectCount(plays, 3);

  chime.stop();
  assert(store.load(error) == IncomingSoundMode::Off);
  std::filesystem::remove_all(root);
}
