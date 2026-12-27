#include "../platform/linux/app/CompanionTools.h"
#include "../platform/linux/app/CompanionUi.h"

#include <lvgl.h>

#include <arpa/inet.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace meshcore_linux;

namespace {
int freePort() {
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) throw std::runtime_error("socket() failed while selecting test port");
  sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    close(fd); throw std::runtime_error("bind() failed while selecting test port");
  }
  socklen_t size = sizeof(addr);
  getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &size);
  int port = ntohs(addr.sin_port);
  close(fd);
  return port;
}

pid_t startNode(const std::string& binary, const std::string& dir, int port,
                int tx_fd, int rx_fd, const int pipe_a_to_b[2], const int pipe_b_to_a[2]) {
  pid_t pid = fork();
  if (pid != 0) return pid;
  if (tx_fd == pipe_a_to_b[1]) { close(pipe_a_to_b[0]); close(pipe_b_to_a[1]); }
  else { close(pipe_a_to_b[1]); close(pipe_b_to_a[0]); }
  if (chdir(dir.c_str()) != 0) _exit(120);
  const int log_fd = open("runtime.log", O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (log_fd >= 0) { dup2(log_fd, STDOUT_FILENO); dup2(log_fd, STDERR_FILENO); close(log_fd); }
  setenv("MESHCORE_TCP_BIND", "127.0.0.1", 1);
  setenv("MESHCORE_TCP_PORT", std::to_string(port).c_str(), 1);
  setenv("MESHCORE_SIM_TX_FD", std::to_string(tx_fd).c_str(), 1);
  setenv("MESHCORE_SIM_RX_FD", std::to_string(rx_fd).c_str(), 1);
  execl(binary.c_str(), binary.c_str(), static_cast<char*>(nullptr));
  _exit(121);
}

void require(bool ok, const std::string& message) {
  if (!ok) throw std::runtime_error(message);
}

bool connectClient(TcpFrameTransport& transport, CompanionTools& client, int port,
                   std::vector<Channel>& channels, std::vector<uint8_t>& public_key,
                   std::string& error, std::string* node_name = nullptr) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(8);
  while (std::chrono::steady_clock::now() < deadline) {
    error.clear();
    if (!transport.connect("127.0.0.1", static_cast<uint16_t>(port), error)) {
      std::this_thread::sleep_for(std::chrono::milliseconds(50)); continue;
    }
    client.resetSession();
    std::vector<uint8_t> self, device;
    if (!client.initialize(self, device, error, 3000)) return false;
    if (node_name && !decodeSelfNodeName(self, *node_name)) {
      error = "invalid Companion node name in self-info";
      return false;
    }
    if (!decodeSelfPublicKey(self, public_key)) { error = "invalid Companion public key in self-info"; return false; }
    const uint8_t slots = device.size() > 3 ? device[3] : 8;
    if (!client.getChannels(slots, channels, error, 3000)) return false;
    error.clear();
    return true;
  }
  error = "SimRadio Companion TCP listener did not start";
  return false;
}

bool containsText(const std::vector<UiMessage>& messages, const std::string& text) {
  for (const auto& item : messages) if (item.text.find(text) != std::string::npos) return true;
  return false;
}

std::string keyHex(const std::vector<uint8_t>& key) {
  static constexpr char digits[] = "0123456789abcdef";
  std::string result;
  result.reserve(key.size() * 2);
  for (uint8_t byte : key) {
    result.push_back(digits[byte >> 4]);
    result.push_back(digits[byte & 0x0f]);
  }
  return result;
}

bool addSimulatedChatContact(int port, const std::vector<uint8_t>& public_key,
                             const std::string& name, std::string& error) {
  if (public_key.size() != 32 || name.size() > 31) {
    error = "invalid simulated contact fields";
    return false;
  }
  TcpFrameTransport transport;
  if (!transport.connect("127.0.0.1", static_cast<uint16_t>(port), error)) return false;
  CompanionTools session(transport);
  std::vector<uint8_t> self_info, device_info;
  if (!session.initialize(self_info, device_info, error, 3000)) return false;
  std::vector<uint8_t> command(148, 0);
  command[0] = 9; // CMD_ADD_UPDATE_CONTACT, same Companion record layout as 0x8A.
  std::copy(public_key.begin(), public_key.end(), command.begin() + 1);
  command[33] = 1; // chat contact
  command[35] = 0; // zero-hop direct path for deterministic simulated delivery
  std::copy(name.begin(), name.end(), command.begin() + 100);
  if (!transport.send(command.data(), command.size())) {
    error = "failed to send synthetic contact command";
    return false;
  }
  std::vector<uint8_t> response;
  if (!transport.receive(response, 3000)) {
    error = "no response to synthetic contact command";
    return false;
  }
  if (response != std::vector<uint8_t>{0}) {
    error = "synthetic contact command returned frame code " +
        (response.empty() ? std::string("empty") : std::to_string(response.front()));
    return false;
  }
  return true;
}

bool lvTreeHasLabelText(lv_obj_t* object, const std::string& expected) {
  if (!object) return false;
  if (lv_obj_check_type(object, &lv_label_class) && expected == lv_label_get_text(object)) return true;
  const uint32_t child_count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < child_count; ++i)
    if (lvTreeHasLabelText(lv_obj_get_child(object, i), expected)) return true;
  return false;
}


pid_t startIsolatedNode(const std::string& binary, const std::string& dir, int port,
                        int tx_fd, int rx_fd, const std::vector<int>& all_fds) {
  pid_t pid = fork();
  if (pid != 0) return pid;
  for (int fd : all_fds) if (fd > 2 && fd != tx_fd && fd != rx_fd) close(fd);
  if (chdir(dir.c_str()) != 0) _exit(120);
  const int log_fd = open("runtime.log", O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (log_fd >= 0) { dup2(log_fd, STDOUT_FILENO); dup2(log_fd, STDERR_FILENO); close(log_fd); }
  setenv("MESHCORE_TCP_BIND", "127.0.0.1", 1);
  setenv("MESHCORE_TCP_PORT", std::to_string(port).c_str(), 1);
  setenv("MESHCORE_SIM_TX_FD", std::to_string(tx_fd).c_str(), 1);
  setenv("MESHCORE_SIM_RX_FD", std::to_string(rx_fd).c_str(), 1);
  execl(binary.c_str(), binary.c_str(), static_cast<char*>(nullptr));
  _exit(121);
}

std::vector<uint8_t> replaceRadioPath(const std::vector<uint8_t>& packet,
                                      uint8_t path_len,
                                      const std::vector<uint8_t>& hop_hashes) {
  if (packet.empty() || ((packet[0] >> 2) & 0x0f) != 5) return {};
  size_t path_at = 1;
  const uint8_t route = packet[0] & 0x03;
  if (route == 0 || route == 3) path_at += 4;
  if (path_at >= packet.size()) return {};
  const uint8_t old_path_len = packet[path_at];
  const size_t old_width = (old_path_len >> 6) + 1;
  const size_t old_hop_bytes = static_cast<size_t>(old_path_len & 0x3f) * old_width;
  if (old_path_len == 0xff || path_at + 1 + old_hop_bytes > packet.size()) return {};
  const size_t new_width = (path_len >> 6) + 1;
  if (hop_hashes.size() != static_cast<size_t>(path_len & 0x3f) * new_width) return {};
  std::vector<uint8_t> copy(packet.begin(), packet.begin() + static_cast<std::ptrdiff_t>(path_at));
  copy.push_back(path_len);
  copy.insert(copy.end(), hop_hashes.begin(), hop_hashes.end());
  copy.insert(copy.end(), packet.begin() + static_cast<std::ptrdiff_t>(path_at + 1 + old_hop_bytes), packet.end());
  return copy;
}

struct RouteSimRadioBridge {
  int a_tx_read = -1, a_rx_write = -1, b_tx_read = -1, b_rx_write = -1;
  std::atomic<bool> stop{false};
  // 0=forward normally, 1=inject A/A/B for the next group packet,
  // 2=inject A for the next group packet and retain its bytes for a later B.
  std::atomic<int> next_mode{0};
  std::atomic<int> injected{0};
  std::atomic<int> next_a_feedback_mode{0}; // 0 none, 1 A/A/B, 2 two paths ending at A
  std::atomic<int> a_feedback_injected{0};
  std::mutex gui_packets_mutex;
  std::vector<std::vector<uint8_t>> gui_packets;
  std::mutex cached_mutex;
  std::vector<uint8_t> cached_packet;
  std::atomic<bool> hold_recipient_acks{false};
  std::atomic<size_t> gui_direct_tx_count{0};
  std::mutex held_ack_mutex;
  std::vector<std::vector<uint8_t>> held_recipient_acks;
  std::thread worker;

  static bool writeFrame(int fd, const std::vector<uint8_t>& packet) {
    if (packet.empty() || packet.size() > 255) return false;
    std::vector<uint8_t> framed;
    framed.reserve(packet.size() + 1);
    framed.push_back(static_cast<uint8_t>(packet.size()));
    framed.insert(framed.end(), packet.begin(), packet.end());
    size_t sent = 0;
    while (sent < framed.size()) {
      const ssize_t count = write(fd, framed.data() + sent, framed.size() - sent);
      if (count > 0) sent += static_cast<size_t>(count);
      else if (count < 0 && errno == EINTR) continue;
      else return false;
    }
    return true;
  }

  static bool writeMeasuredFrame(int fd, const std::vector<uint8_t>& packet, int8_t snr_quarters) {
    if (packet.empty() || packet.size() > 255) return false;
    std::vector<uint8_t> framed{0, 0xa7, static_cast<uint8_t>(snr_quarters),
                                static_cast<uint8_t>(packet.size())};
    framed.insert(framed.end(), packet.begin(), packet.end());
    size_t sent = 0;
    while (sent < framed.size()) {
      const ssize_t count = write(fd, framed.data() + sent, framed.size() - sent);
      if (count > 0) sent += static_cast<size_t>(count);
      else if (count < 0 && errno == EINTR) continue;
      else return false;
    }
    return true;
  }

  void start() {
    worker = std::thread([this] {
      auto loop_direction = [this](int source, int destination, std::vector<uint8_t>& pending,
                                   bool from_b) {
        uint8_t bytes[1024];
        for (;;) {
          const ssize_t count = read(source, bytes, sizeof(bytes));
          if (count > 0) pending.insert(pending.end(), bytes, bytes + count);
          else if (count < 0 && errno == EINTR) continue;
          else break;
        }
        size_t consumed = 0;
        while (pending.size() - consumed >= 1) {
          const size_t size = pending[consumed];
          if (size == 0 || size > 255) { ++consumed; continue; }
          if (pending.size() - consumed < size + 1) break;
          std::vector<uint8_t> packet(pending.begin() + static_cast<std::ptrdiff_t>(consumed + 1),
              pending.begin() + static_cast<std::ptrdiff_t>(consumed + 1 + size));
          consumed += size + 1;
          const bool recipient_ack = !packet.empty() && ((packet[0] >> 2) & 0x0f) == 3;
          const bool direct_text = !packet.empty() && ((packet[0] >> 2) & 0x0f) == 2;
          if (!from_b && direct_text) gui_direct_tx_count.fetch_add(1);
          if (from_b && recipient_ack && hold_recipient_acks.load()) {
            std::lock_guard<std::mutex> lock(held_ack_mutex);
            held_recipient_acks.push_back(std::move(packet));
            continue;
          }
          const bool group_text = !packet.empty() && ((packet[0] >> 2) & 0x0f) == 5;
          int a_mode = 0;
          if (!from_b && group_text) {
            std::lock_guard<std::mutex> lock(gui_packets_mutex);
            gui_packets.push_back(packet);
            a_mode = next_a_feedback_mode.exchange(0);
          }
          if (a_mode != 0) {
            auto route_a = replaceRadioPath(packet, 1, {0x33});
            auto route_b = replaceRadioPath(packet, 2, {0x11, 0x44});
            auto route_a_via_intermediate = replaceRadioPath(packet, 2, {0x11, 0x33});
            if (route_a.empty() || route_b.empty() || route_a_via_intermediate.empty()) {
              writeFrame(destination, packet);
              continue;
            }
            writeFrame(destination, packet);
            if (a_mode == 1) {
              writeMeasuredFrame(a_rx_write, route_a, -20);
              writeMeasuredFrame(a_rx_write, route_a, -12);
              writeMeasuredFrame(a_rx_write, route_b, 8);
              a_feedback_injected.store(3);
            } else if (a_mode == 2) {
              writeMeasuredFrame(a_rx_write, route_a, -80);
              writeMeasuredFrame(a_rx_write, route_a_via_intermediate, -40);
              a_feedback_injected.store(2);
            } else if (a_mode == 3) {
              auto direct = replaceRadioPath(packet, 0, {});
              writeMeasuredFrame(a_rx_write, direct, -16);
              a_feedback_injected.store(1);
            }
            continue;
          }
          const int mode = from_b && !packet.empty() && ((packet[0] >> 2) & 0x0f) == 5
              ? next_mode.exchange(0) : 0;
          if (mode != 0) {
            auto route_a = replaceRadioPath(packet, 1, {0x22});
            auto route_b = replaceRadioPath(packet, 2, {0x11, 0x22});
            if (route_a.empty() || route_b.empty()) {
              writeFrame(destination, packet);
              continue;
            }
            {
              std::lock_guard<std::mutex> lock(cached_mutex);
              cached_packet = packet;
            }
            if (mode == 1) {
              writeFrame(destination, route_a);
              writeFrame(destination, route_a);
              writeFrame(destination, route_b);
              injected.store(3);
            } else {
              writeFrame(destination, route_a);
              injected.store(1);
            }
          } else {
            writeFrame(destination, packet);
          }
        }
        if (consumed) pending.erase(pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(consumed));
      };
      std::vector<uint8_t> a_pending, b_pending;
      while (!stop.load()) {
        loop_direction(a_tx_read, b_rx_write, a_pending, false);
        loop_direction(b_tx_read, a_rx_write, b_pending, true);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
    });
  }

  bool injectCachedRouteB() {
    std::vector<uint8_t> original;
    {
      std::lock_guard<std::mutex> lock(cached_mutex);
      original = cached_packet;
    }
    if (original.empty()) return false;
    auto route_b = replaceRadioPath(original, 2, {0x11, 0x22});
    return writeFrame(a_rx_write, route_b);
  }

  size_t capturedGuiPacketCount() {
    std::lock_guard<std::mutex> lock(gui_packets_mutex);
    return gui_packets.size();
  }

  std::vector<uint8_t> capturedGuiPacket(size_t index) {
    std::lock_guard<std::mutex> lock(gui_packets_mutex);
    return index < gui_packets.size() ? gui_packets[index] : std::vector<uint8_t>{};
  }

  size_t heldAckCount() {
    std::lock_guard<std::mutex> lock(held_ack_mutex);
    return held_recipient_acks.size();
  }

  bool injectHeldAck(size_t index) {
    std::vector<uint8_t> packet;
    {
      std::lock_guard<std::mutex> lock(held_ack_mutex);
      if (index >= held_recipient_acks.size()) return false;
      packet = held_recipient_acks[index];
    }
    return writeFrame(a_rx_write, packet);
  }

  void discardHeldAcks() {
    std::lock_guard<std::mutex> lock(held_ack_mutex);
    held_recipient_acks.clear();
  }

  void close() {
    stop.store(true);
    if (worker.joinable()) worker.join();
  }
};

bool runRouteSimRadioCases(const std::string& binary, const std::string& root) {
  const std::string dir_a = root + "/route-node-a";
  const std::string dir_b = root + "/route-node-b";
  std::filesystem::create_directories(dir_a);
  std::filesystem::create_directories(dir_b);
  int a_tx[2], a_rx[2], b_tx[2], b_rx[2];
  if (pipe(a_tx) || pipe(a_rx) || pipe(b_tx) || pipe(b_rx)) {
    std::cerr << "MULTI_ROUTE pipe setup failed\n";
    return false;
  }
  const std::vector<int> all_fds{a_tx[0], a_tx[1], a_rx[0], a_rx[1],
      b_tx[0], b_tx[1], b_rx[0], b_rx[1]};
  const int port_a = freePort(), port_b = freePort();
  const pid_t node_a = startIsolatedNode(binary, dir_a, port_a, a_tx[1], a_rx[0], all_fds);
  const pid_t node_b = startIsolatedNode(binary, dir_b, port_b, b_tx[1], b_rx[0], all_fds);
  close(a_tx[1]); close(a_rx[0]); close(b_tx[1]); close(b_rx[0]);
  if (node_a <= 0 || node_b <= 0) {
    if (node_a > 0) kill(node_a, SIGTERM);
    if (node_b > 0) kill(node_b, SIGTERM);
    for (int fd : {a_tx[0], a_rx[1], b_tx[0], b_rx[1]}) close(fd);
    std::cerr << "MULTI_ROUTE could not start both SimRadio companions\n";
    return false;
  }
  for (int fd : {a_tx[0], b_tx[0]}) {
    const int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0) fcntl(fd, F_SETFL, flags | O_NONBLOCK);
  }
  RouteSimRadioBridge bridge;
  bridge.a_tx_read = a_tx[0]; bridge.a_rx_write = a_rx[1];
  bridge.b_tx_read = b_tx[0]; bridge.b_rx_write = b_rx[1];
  bridge.start();
  bool ok = false;
  try {
    std::string error;
    TcpFrameTransport peer_transport;
    CompanionTools peer_client(peer_transport);
    std::vector<Channel> peer_channels;
    std::vector<uint8_t> peer_key;
    require(connectClient(peer_transport, peer_client, port_b, peer_channels, peer_key, error),
        "route-case peer handshake failed: " + error);
    TcpFrameTransport gui_transport;
    CompanionTools gui_client(gui_transport);
    std::vector<Channel> gui_channels;
    std::vector<uint8_t> gui_key;
    std::string gui_node_name;
    require(connectClient(gui_transport, gui_client, port_a, gui_channels, gui_key, error,
                          &gui_node_name),
        "route-case GUI handshake failed: " + error);
    require(!gui_channels.empty() && gui_channels[0].index == 0,
        "route-case GUI has no channel 0");
    require(!peer_channels.empty() && peer_channels[0].secret == gui_channels[0].secret,
        "isolated SimRadio peers do not share channel 0 secret");
    std::cerr << "MULTI_ROUTE channel0_match=1\n";
    const std::string ui_state = root + "/route-ui-state";
    auto ui = std::make_unique<CompanionUi>(gui_client, gui_channels, ui_state, gui_key);
    ui->setLocalNodeName(gui_node_name);
    ui->setStatus("TCP connected");
    ui->key(UiKey::Enter);

    auto sendOutgoing = [&](const std::string& text, uint32_t timestamp) {
      ui->setSendTimestampForTest(timestamp);
      ui->key(UiKey::Tab);
      for (unsigned char c : text) ui->text(c);
      ui->key(UiKey::Send);
      require(!ui->messages().empty() && ui->messages().back().outgoing &&
              ui->messages().back().text == text && ui->messages().back().state == "Queued",
          "GUI send did not leave one Queued outgoing history entry");
    };
    auto waitForTxState = [&](size_t index, const std::string& state) {
      const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
      while (std::chrono::steady_clock::now() < deadline &&
             (index >= ui->messages().size() || ui->messages()[index].state != state)) {
        ui->pollCompanion(20);
        lv_timer_handler();
      }
      require(index < ui->messages().size() && ui->messages()[index].state == state,
          "GUI did not apply correlated local TX result: " + state);
    };
    auto waitForOutgoingRx = [&](size_t rx_goal, int injected_goal) {
      const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
      while (bridge.a_feedback_injected.load() < injected_goal &&
             std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      require(bridge.a_feedback_injected.load() >= injected_goal,
          "SimRadio did not inject the requested outgoing retransmissions");
      while (ui->receivedRxLogCountForTest() < rx_goal &&
             std::chrono::steady_clock::now() < deadline) {
        ui->pollCompanion(20);
        lv_timer_handler();
      }
      require(ui->receivedRxLogCountForTest() >= rx_goal,
          "GUI did not observe all relayed 0x88 frames over TCP");
    };
    auto reportOutgoingRx = [&](const char* scenario, size_t begin, size_t count) {
      const auto& frames = ui->channelRxLogFramesForTest();
      require(begin + count <= frames.size(), "outgoing RX_LOG_DATA snapshot lost copies");
      for (size_t i = begin; i < begin + count; ++i) {
        ChannelRouteObservation observation;
        require(decodeIncomingChannelRoute(gui_channels, frames[i], observation),
            "outgoing RX_LOG_DATA could not decode channel route");
        size_t candidates = 0;
        for (const auto& message : ui->messages()) {
          if (message.outgoing && message.timestamp == observation.sender_timestamp &&
              observation.text == gui_node_name + ": " + message.text)
            ++candidates;
        }
        std::cerr << "OUTGOING rx scenario=" << scenario << " ordered_path=";
        const unsigned hops = observation.route.path_len & 0x3f;
        const unsigned width = (observation.route.path_len >> 6) + 1;
        if (hops == 0) std::cerr << "Direct";
        else for (size_t j = 0; j < observation.route.hop_hashes.size(); ++j) {
          if (j) std::cerr << ',';
          std::cerr << std::hex << std::setw(2) << std::setfill('0')
                    << static_cast<unsigned>(observation.route.hop_hashes[j]);
        }
        std::cerr << std::dec << " hops=" << hops << " width=" << width
                  << " snr_db=" << (static_cast<double>(observation.route.snr_quarters) / 4.0)
                  << " exact_outgoing_candidates=" << candidates
                  << " assigned=" << (candidates == 1 ? "yes" : "no") << '\n';
      }
    };

    // No returned RF copy leaves local TX completion as Sent and no relay row.
    const size_t no_echo_rx = ui->receivedRxLogCountForTest();
    const size_t no_echo_history = ui->channelHistoryMessageCountForTest();
    const uint64_t no_echo_unread = ui->unreadCount(0);
    const size_t no_echo_packet = bridge.capturedGuiPacketCount();
    const size_t no_echo_index = ui->channelHistoryMessageCountForTest();
    sendOutgoing("GUI no echo", 1800000300);
    waitForTxState(no_echo_index, "Sent");
    const auto no_echo_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (bridge.capturedGuiPacketCount() == no_echo_packet &&
           std::chrono::steady_clock::now() < no_echo_deadline)
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    require(bridge.capturedGuiPacketCount() == no_echo_packet + 1 &&
            ui->channelHistoryMessageCountForTest() == no_echo_history + 1 &&
            ui->messages().back().state == "Sent" && ui->outgoingMessageStatusForTest(no_echo_index) == "Sent" &&
            ui->messages().back().routes.empty() &&
            ui->receivedRxLogCountForTest() == no_echo_rx && ui->unreadCount(0) == no_echo_unread &&
            !ui->incomingNotificationActive(),
        "no-echo send did not show local TX completion or gained a relay route");
    ui->key(UiKey::ViewRoute);
    require(ui->screen() == UiScreen::MessageRouteList &&
            ui->selectedMessageRouteCountForTest() == 0,
        "V did not open the zero-relay state for an outgoing message without echo");
    ui->key(UiKey::Back);

    bridge.a_feedback_injected.store(0);
    bridge.next_a_feedback_mode.store(3);
    const size_t direct_rx = ui->receivedRxLogCountForTest();
    const size_t direct_history = ui->channelHistoryMessageCountForTest();
    sendOutgoing("GUI direct echo", 1800000304);
    waitForOutgoingRx(direct_rx + 1, 1);
    require(ui->channelHistoryMessageCountForTest() == direct_history + 1 &&
            ui->messages().back().state == "Sent" && ui->messages().back().routes.empty(),
        "zero-hop echo counted as a heard relay");

    // The GUI-originated packet is forwarded through the SimRadio pipe, then
    // returned through the sender radio's RX FD as two A copies and one B copy.
    bridge.a_feedback_injected.store(0);
    bridge.next_a_feedback_mode.store(1);
    const size_t aab_rx = ui->receivedRxLogCountForTest();
    const size_t aab_frame_begin = ui->channelRxLogFramesForTest().size();
    const size_t aab_history = ui->channelHistoryMessageCountForTest();
    const uint64_t aab_unread = ui->unreadCount(0);
    sendOutgoing("GUI AAB", 1800000301);
    waitForOutgoingRx(aab_rx + 3, 3);
    reportOutgoingRx("AAB", aab_frame_begin, 3);
    require(ui->messages().back().state == "Sent" &&
            ui->outgoingMessageStatusForTest(ui->messages().size() - 1) == "Heard from 2 relays",
        "A/A/B did not update the same visible row to Heard from 2 relays");
    require(ui->channelHistoryMessageCountForTest() == aab_history + 1 &&
            ui->messages().back().routes.size() == 2 &&
            ui->messages().back().routes[0].hop_hashes == std::vector<uint8_t>({0x11, 0x44}) &&
            ui->messages().back().routes[1].hop_hashes == std::vector<uint8_t>({0x33}) &&
            ui->messages().back().routes[0].has_snr && ui->messages().back().routes[1].has_snr &&
            ui->messages().back().routes[0].snr_quarters == 8 &&
            ui->messages().back().routes[1].snr_quarters == -12 &&
            ui->unreadCount(0) == aab_unread && !ui->incomingNotificationActive(),
        "outgoing A/A/B did not store two distinct last-hop relay rows with newest paths/SNR");
    std::cerr << "OUTGOING case=A/A/B rx=3 history_delta=1 distinct_last_hops=2 "
              << "A_path=33 snr_db=-3 B_path=11,44 snr_db=2 unread_delta=0 alerts=0\n";
    ui->key(UiKey::ViewRoute);
    require(ui->screen() == UiScreen::MessageRouteList &&
            ui->selectedMessageRouteCountForTest() == 2,
        "V did not open the outgoing heard-relay list");
    ui->key(UiKey::Enter);
    require(ui->screen() == UiScreen::MessageRoute &&
            lvTreeHasLabelText(lv_screen_active(), "Hop 1: 11") &&
            lvTreeHasLabelText(lv_screen_active(), "Hop 2: 44"),
        "Enter did not open the selected outgoing relay's ordered full path");
    ui->key(UiKey::Back);
    require(ui->screen() == UiScreen::MessageRouteList,
        "Esc did not return from outgoing full path to relay list");
    ui->key(UiKey::Down);
    ui->key(UiKey::Enter);
    require(ui->screen() == UiScreen::MessageRoute &&
            lvTreeHasLabelText(lv_screen_active(), "Hop 1: 33"),
        "the second heard relay did not open its own path");
    ui->key(UiKey::Back);
    ui->key(UiKey::Back);

    // Two different ordered paths ending at A collapse to one last-hop row;
    // the later observation replaces that row's full path and SNR.
    bridge.a_feedback_injected.store(0);
    bridge.next_a_feedback_mode.store(2);
    const size_t same_relay_rx = ui->receivedRxLogCountForTest();
    const size_t same_relay_frame_begin = ui->channelRxLogFramesForTest().size();
    const size_t same_relay_history = ui->channelHistoryMessageCountForTest();
    const uint64_t same_relay_unread = ui->unreadCount(0);
    sendOutgoing("GUI same relay", 1800000302);
    waitForOutgoingRx(same_relay_rx + 2, 2);
    reportOutgoingRx("same_relay", same_relay_frame_begin, 2);
    require(ui->channelHistoryMessageCountForTest() == same_relay_history + 1 &&
            ui->outgoingMessageStatusForTest(ui->messages().size() - 1) == "Heard from 1 relay" &&
            ui->messages().back().routes.size() == 1 &&
            ui->messages().back().routes[0].hop_hashes == std::vector<uint8_t>({0x11, 0x33}) &&
            ui->messages().back().routes[0].path_len == 2 &&
            ui->messages().back().routes[0].snr_quarters == -40 &&
            ui->unreadCount(0) == same_relay_unread && !ui->incomingNotificationActive(),
        "paths ending at the same relay were not collapsed to the newest full path");
    ui->key(UiKey::ViewRoute);
    require(ui->screen() == UiScreen::MessageRouteList &&
            ui->selectedMessageRouteCountForTest() == 1,
        "same-relay retransmissions did not show one heard-relay row");
    ui->key(UiKey::Back);

    // Same channel/text/timestamp produces two identical outgoing packet
    // payload identities. The returned copies must remain unassigned.
    bridge.a_feedback_injected.store(0);
    bridge.next_a_feedback_mode.store(1);
    const size_t identical_rx = ui->receivedRxLogCountForTest();
    const size_t identical_frame_begin = ui->channelRxLogFramesForTest().size();
    const size_t identical_history = ui->channelHistoryMessageCountForTest();
    const uint64_t identical_unread = ui->unreadCount(0);
    sendOutgoing("same second", 1800000303);
    sendOutgoing("same second", 1800000303);
    waitForOutgoingRx(identical_rx + 3, 3);
    waitForTxState(identical_history, "Sent");
    waitForTxState(identical_history + 1, "Sent");
    reportOutgoingRx("identical_same_second", identical_frame_begin, 3);
    require(ui->channelHistoryMessageCountForTest() == identical_history + 2 &&
            ui->messages().size() >= 2 &&
            ui->messages()[ui->messages().size() - 1].state == "Sent" &&
            ui->messages()[ui->messages().size() - 2].state == "Sent" &&
            ui->messages()[ui->messages().size() - 1].routes.empty() &&
            ui->messages()[ui->messages().size() - 2].routes.empty() &&
            ui->unreadCount(0) == identical_unread && !ui->incomingNotificationActive(),
        "ambiguous identical same-second sends received an assigned route");
    ui->key(UiKey::ViewRoute);
    require(ui->screen() == UiScreen::MessageRouteList &&
            ui->selectedMessageRouteCountForTest() == 0,
        "V did not show the zero-relay state for ambiguous outgoing sends");
    ui->key(UiKey::Back);
    std::cerr << "OUTGOING case=identical_same_second sends=2 rx=3 candidates=2 "
              << "history_delta=2 assigned_routes=0\n";

    // A one-shot local start failure is reported by the real Dispatcher
    // logTxFail hook and must update this exact queued row.
    {
      std::ofstream fail_once(dir_a + "/.sim-fail-next-group-tx");
      fail_once << "fail";
    }
    const size_t failed_index = ui->channelHistoryMessageCountForTest();
    sendOutgoing("GUI simulated TX failure", 1800000305);
    waitForTxState(failed_index, "Not sent");
    require(ui->outgoingMessageStatusForTest(failed_index) == "Not sent",
        "simulated radio TX failure did not update the same visible row");
    std::cerr << "OUTGOING case=simulated_tx_failure history_delta=1 status=Not_sent\n";

    // Reopen the GUI over the same Companion and confirm relay observations
    // are in the history store rather than only in memory.
    ui.reset();
    gui_transport.close();
    require(connectClient(gui_transport, gui_client, port_a, gui_channels, gui_key, error,
                          &gui_node_name), "GUI route-history reconnect failed: " + error);
    ui = std::make_unique<CompanionUi>(gui_client, gui_channels, ui_state, gui_key);
    ui->setLocalNodeName(gui_node_name);
    ui->key(UiKey::Enter);
    const auto restored_aab = std::find_if(ui->messages().begin(), ui->messages().end(),
        [](const UiMessage& item) { return item.outgoing && item.text == "GUI AAB"; });
    const auto restored_same_relay = std::find_if(ui->messages().begin(), ui->messages().end(),
        [](const UiMessage& item) { return item.outgoing && item.text == "GUI same relay"; });
    require(restored_aab != ui->messages().end() && restored_aab->routes.size() == 2 &&
            restored_same_relay != ui->messages().end() && restored_same_relay->routes.size() == 1 &&
            restored_same_relay->routes[0].hop_hashes == std::vector<uint8_t>({0x11, 0x33}),
        "outgoing heard-relay history did not survive GUI reconnect/restart");
    std::cerr << "OUTGOING persistence=reopened aab_relays=2 same_relay_relays=1\n";

    const size_t route_test_message_base = ui->messages().size();
    require(peer_client.sendChannelMessage(0, "route pipe baseline", 1800000209,
        error, 3000), "route-case baseline message was not accepted: " + error);
    ui->syncQueuedMessages();
    const auto baseline_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (ui->messages().size() == route_test_message_base &&
           std::chrono::steady_clock::now() < baseline_deadline) {
      ui->pollCompanion(20); lv_timer_handler();
      ui->syncQueuedMessages();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    require(ui->messages().size() == route_test_message_base + 1 &&
            containsText(ui->messages(), "route pipe baseline"),
        "unmodified SimRadio pipe did not deliver the route-case baseline");

    // The test radio bridge repeats the exact packet produced by node B and
    // varies only its ordered path bytes. All three copies enter SimRadio RX,
    // then normal Companion decode/log/queue and the GUI TCP receiver.
    bridge.injected.store(0);
    bridge.next_mode.store(1);
    constexpr uint32_t before_timestamp = 1800000210;
    const size_t incoming_aab_base = ui->messages().size();
    require(peer_client.sendChannelMessage(0, "A A B before append", before_timestamp,
        error, 3000), "A/A/B route packet was not accepted: " + error);
    const auto injection_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (bridge.injected.load() != 3 && std::chrono::steady_clock::now() < injection_deadline)
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    require(bridge.injected.load() == 3, "SimRadio did not inject the three A/A/B path copies");
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    const size_t before_rx = ui->receivedRxLogCountForTest();
    ui->syncQueuedMessages(); // Queue response drains the interleaved 0x88 events too.
    const auto before_message_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (ui->messages().size() == incoming_aab_base &&
           std::chrono::steady_clock::now() < before_message_deadline) {
      ui->pollCompanion(20);
      lv_timer_handler();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const size_t before_rx_total = ui->receivedRxLogCountForTest();
    require(before_rx_total >= before_rx + 3,
        "GUI TCP path did not receive all three native SimRadio RX_LOG_DATA events");
    require(ui->messages().size() == incoming_aab_base + 1 &&
            containsText(ui->messages(), "A A B before append") &&
            ui->messages().back().routes.size() == 2,
        "A/A/B before append did not add one message with two route rows");
    ui->key(UiKey::ViewRoute);
    require(ui->screen() == UiScreen::MessageRouteList && ui->selectedMessageRouteCountForTest() == 2,
        "V did not open the A/A/B route list");
    require(saveSimulatorScreenshot(root + "/simradio-route-list-320x170.ppm"),
        "route list screenshot capture failed");
    ui->key(UiKey::Enter);
    require(ui->screen() == UiScreen::MessageRoute,
        "Enter did not open a selected full SimRadio path");
    require(saveSimulatorScreenshot(root + "/simradio-route-detail-320x170.ppm"),
        "route detail screenshot capture failed");
    ui->key(UiKey::Back); ui->key(UiKey::Back);
    std::cerr << "MULTI_ROUTE case=A/A/B_before_append injected=3 tcp_rx="
              << before_rx_total - before_rx << " history_entries=1 route_rows=2 V=selectable\n";

    // Store A first; replay the same packet through the SimRadio RX FD with
    // path B only after the queue record is visible in GUI history.
    bridge.injected.store(0);
    bridge.next_mode.store(2);
    constexpr uint32_t after_timestamp = 1800000211;
    const size_t messages_before = ui->channelHistoryMessageCountForTest();
    const uint64_t unread_before = ui->unreadCount(0);
    const size_t late_case_rx_before = ui->receivedRxLogCountForTest();
    require(peer_client.sendChannelMessage(0, "B after A stored", after_timestamp,
        error, 3000), "late-route packet was not accepted: " + error);
    const auto one_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (bridge.injected.load() != 1 && std::chrono::steady_clock::now() < one_deadline)
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    require(bridge.injected.load() == 1, "SimRadio did not inject the first path A copy");
    ui->syncQueuedMessages();
    const auto stored_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (ui->channelHistoryMessageCountForTest() == messages_before &&
           std::chrono::steady_clock::now() < stored_deadline) {
      ui->pollCompanion(0); lv_timer_handler();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    require(ui->channelHistoryMessageCountForTest() == messages_before + 1 &&
            ui->messages().back().routes.size() == 1,
        "the path A message was not stored before late path B");
    const size_t late_a_rx_count = ui->receivedRxLogCountForTest() - late_case_rx_before;
    const size_t late_rx_before = ui->receivedRxLogCountForTest();
    require(bridge.injectCachedRouteB(), "could not replay the simulated transmission over SimRadio RX");
    const auto late_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (ui->receivedRxLogCountForTest() == late_rx_before &&
           std::chrono::steady_clock::now() < late_deadline) {
      ui->pollCompanion(0); lv_timer_handler();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ui->pollCompanion(0); // ingest the captured RX event before the next event wait
    require(ui->receivedRxLogCountForTest() == late_rx_before + 1,
        "late path B did not arrive as one GUI-side RX_LOG_DATA event");
    require(ui->channelHistoryMessageCountForTest() == messages_before + 1 &&
            ui->unreadCount(0) == unread_before && !ui->incomingNotificationActive(),
        "late route reception duplicated message/unread/alert handling");
    const auto late_routes = ui->messages().back().routes;
    require(late_routes.size() == 2 && late_routes[0].path_len == 2 &&
            late_routes[1].path_len == 1,
        "late path B did not appear first in the route list while preserving A");
    ui->key(UiKey::ViewRoute);
    require(ui->screen() == UiScreen::MessageRouteList && ui->selectedMessageRouteCountForTest() == 2,
        "V did not open the late-B route list");
    std::cerr << "MULTI_ROUTE case=B_after_A_stored injected=2 tcp_rx_A=" << late_a_rx_count
              << " tcp_rx_B=" << ui->receivedRxLogCountForTest() - late_case_rx_before - late_a_rx_count
              << " tcp_rx_total=" << ui->receivedRxLogCountForTest() - late_case_rx_before
              << " history_entries=1 route_rows=2 V=selectable unread_delta=0 alerts=0\n";
    ok = true;
  } catch (const std::exception& e) {
    std::cerr << "MULTI_ROUTE failed: " << e.what() << " logs=" << root << '\n';
  }
  bridge.close();
  kill(node_a, SIGTERM); kill(node_b, SIGTERM);
  int status = 0; waitpid(node_a, &status, 0); waitpid(node_b, &status, 0);
  for (int fd : {a_tx[0], a_rx[1], b_tx[0], b_rx[1]}) close(fd);
  return ok;
}

bool runDirectAckSimRadioCases(const std::string& binary, const std::string& root) {
  const std::string dir_a = root + "/dm-node-a";
  const std::string dir_b = root + "/dm-node-b";
  std::filesystem::create_directories(dir_a);
  std::filesystem::create_directories(dir_b);
  int a_tx[2], a_rx[2], b_tx[2], b_rx[2];
  if (pipe(a_tx) || pipe(a_rx) || pipe(b_tx) || pipe(b_rx)) {
    std::cerr << "DM_ACK pipe setup failed\n";
    return false;
  }
  const std::vector<int> all_fds{a_tx[0], a_tx[1], a_rx[0], a_rx[1],
      b_tx[0], b_tx[1], b_rx[0], b_rx[1]};
  const int port_a = freePort(), port_b = freePort();
  const pid_t node_a = startIsolatedNode(binary, dir_a, port_a, a_tx[1], a_rx[0], all_fds);
  const pid_t node_b = startIsolatedNode(binary, dir_b, port_b, b_tx[1], b_rx[0], all_fds);
  close(a_tx[1]); close(a_rx[0]); close(b_tx[1]); close(b_rx[0]);
  if (node_a <= 0 || node_b <= 0) {
    if (node_a > 0) kill(node_a, SIGTERM);
    if (node_b > 0) kill(node_b, SIGTERM);
    for (int fd : {a_tx[0], a_rx[1], b_tx[0], b_rx[1]}) close(fd);
    std::cerr << "DM_ACK could not start both SimRadio companions\n";
    return false;
  }
  for (int fd : {a_tx[0], b_tx[0]}) {
    const int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0) fcntl(fd, F_SETFL, flags | O_NONBLOCK);
  }
  RouteSimRadioBridge bridge;
  bridge.a_tx_read = a_tx[0]; bridge.a_rx_write = a_rx[1];
  bridge.b_tx_read = b_tx[0]; bridge.b_rx_write = b_rx[1];
  bridge.start();
  bool ok = false;
  try {
    std::string error;
    std::vector<Channel> ui_channels, peer_channels;
    std::vector<uint8_t> ui_key, peer_key;
    {
      TcpFrameTransport probe_transport;
      CompanionTools probe(probe_transport);
      require(connectClient(probe_transport, probe, port_a, ui_channels, ui_key, error),
          "DM GUI Companion identity probe failed: " + error);
    }
    {
      TcpFrameTransport probe_transport;
      CompanionTools probe(probe_transport);
      require(connectClient(probe_transport, probe, port_b, peer_channels, peer_key, error),
          "DM peer Companion identity probe failed: " + error);
    }
    std::cerr << "DM_ACK node_keys_distinct=" << (ui_key != peer_key) << '\n';
    require(ui_key != peer_key, "isolated SimRadio nodes unexpectedly share a node identity");
    const bool added_peer = addSimulatedChatContact(port_a, peer_key, "SimRadio peer", error);
    require(added_peer, "could not add the peer chat contact to the GUI Companion: " + error);
    error.clear();
    const bool added_gui = addSimulatedChatContact(port_b, ui_key, "SimRadio GUI", error);
    require(added_gui, "could not add the GUI chat contact to the peer Companion: " + error);
    TcpFrameTransport ui_transport, peer_transport;
    CompanionTools ui_client(ui_transport), peer_client(peer_transport);
    require(connectClient(ui_transport, ui_client, port_a, ui_channels, ui_key, error),
        "DM GUI Companion handshake failed: " + error);
    require(connectClient(peer_transport, peer_client, port_b, peer_channels, peer_key, error),
        "DM peer Companion handshake failed: " + error);
    auto ui = std::make_unique<CompanionUi>(ui_client, ui_channels,
        root + "/dm-ui-state", ui_key);
    Contact synthetic_peer;
    synthetic_peer.public_key = keyHex(peer_key);
    synthetic_peer.name = "SimRadio peer";
    synthetic_peer.type = 1;
    synthetic_peer.path_len = 0;
    ui->setContacts({synthetic_peer});
    auto peer_ui = std::make_unique<CompanionUi>(peer_client, peer_channels,
        root + "/dm-peer-ui-state", peer_key);
    Contact synthetic_sender;
    synthetic_sender.public_key = keyHex(ui_key);
    synthetic_sender.name = "SimRadio GUI";
    synthetic_sender.type = 1;
    peer_ui->setContacts({synthetic_sender});
    peer_ui->key(UiKey::Right);
    peer_ui->key(UiKey::Enter);
    require(peer_ui->screen() == UiScreen::Conversation,
        "peer GUI did not open the sender DM conversation");
    ui->key(UiKey::Right);
    require(ui->screen() == UiScreen::Contacts, "GUI did not open its contact list");
    ui->key(UiKey::Enter);
    require(ui->screen() == UiScreen::Conversation,
        "GUI did not open the peer DM conversation");

    auto send = [&](const std::string& text) {
      ui->key(UiKey::Tab);
      for (unsigned char c : text) ui->text(c);
      ui->key(UiKey::Send);
      require(!ui->messages().empty() && ui->messages().back().outgoing &&
              ui->messages().back().text == text,
          "GUI did not append the outgoing DM history row");
      return ui->messages().size() - 1;
    };
    auto pumpUntil = [&](const std::function<bool()>& condition, int seconds,
                         const std::string& error_text) {
      const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
      while (!condition() && std::chrono::steady_clock::now() < deadline) {
        ui->pollCompanion(20);
        lv_timer_handler();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
      }
      require(condition(), error_text);
    };

    size_t tx_before = bridge.gui_direct_tx_count.load();
    const size_t immediate = send("dm-immediate-ack");
    pumpUntil([&] { return ui->messages()[immediate].state == "Delivered"; }, 8,
        "DM with an immediate recipient ACK did not become Delivered");
    require(bridge.gui_direct_tx_count.load() == tx_before + 1,
        "immediate ACK did not stop retries after the initial DM attempt");
    peer_ui->syncQueuedMessages();
    require(peer_ui->messages().size() == 1 &&
            peer_ui->messages()[0].text == "dm-immediate-ack",
        "receiver GUI did not show the immediate-ACK DM exactly once");
    std::cerr << "DM_ACK case=immediate history_rows=" << ui->messages().size()
              << " attempts=1 status=Delivered\n";

    bridge.hold_recipient_acks.store(true);
    tx_before = bridge.gui_direct_tx_count.load();
    const size_t silent = send("dm-no-ack");
    require(ui->messages()[silent].state == "Waiting for confirmation",
        "Companion send acceptance was incorrectly displayed as Delivered");
    pumpUntil([&] { return bridge.heldAckCount() >= 8; }, 35,
        "SimRadio did not capture all eight retry ACKs for the no-ACK case");
    pumpUntil([&] { return ui->messages()[silent].state == "No delivery confirmation"; }, 10,
        "eight DM attempts without an ACK did not reach No delivery confirmation");
    require(bridge.gui_direct_tx_count.load() - tx_before == 8,
        "no-ACK DM did not make exactly eight total attempts");
    const size_t rows_after_silent = ui->messages().size();
    require(rows_after_silent == silent + 1,
        "ACK timeout created a duplicate outgoing DM row");
    peer_ui->syncQueuedMessages();
    require(peer_ui->messages().size() == 2 &&
            std::count_if(peer_ui->messages().begin(), peer_ui->messages().end(),
                [](const UiMessage& item) { return item.text == "dm-no-ack"; }) == 1,
        "retries created duplicate visible messages in the receiving GUI");
    require(bridge.injectHeldAck(0), "could not replay an ACK after the final timeout");
    pumpUntil([&] { return ui->messages()[silent].state == "Delivered"; }, 3,
        "late ACK after the final retry did not deliver the original row");
    const size_t attempts_after_final_delivery = bridge.gui_direct_tx_count.load();
    const auto no_more_retry_deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1200);
    while (std::chrono::steady_clock::now() < no_more_retry_deadline) {
      ui->pollCompanion(0); lv_timer_handler();
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    require(bridge.gui_direct_tx_count.load() == attempts_after_final_delivery,
        "late delivery ACK did not cancel all future retries");
    std::cerr << "DM_ACK case=no_ack history_rows=" << rows_after_silent
              << " attempts=" << attempts_after_final_delivery - tx_before
              << " status=No delivery confirmation->Delivered receiver_rows=1\n";

    bridge.discardHeldAcks();
    bridge.hold_recipient_acks.store(true);
    tx_before = bridge.gui_direct_tx_count.load();
    size_t ack_base = bridge.heldAckCount();
    const size_t after_retry = send("dm-ack-after-retry");
    pumpUntil([&] { return ui->messages()[after_retry].state == "Retrying 2/8" &&
                           bridge.heldAckCount() >= ack_base + 2; }, 8,
        "DM did not send a second attempt before the retry ACK test");
    require(bridge.gui_direct_tx_count.load() - tx_before == 2,
        "ACK-after-retry test did not make exactly two attempts before ACK");
    require(bridge.injectHeldAck(ack_base + 1), "could not inject the retry attempt ACK");
    pumpUntil([&] { return ui->messages()[after_retry].state == "Delivered"; }, 3,
        "ACK for the retry attempt did not deliver its history row");
    require(ui->messages().size() == after_retry + 1,
        "retry ACK created a duplicate outgoing history row");
    const size_t retry_delivery_tx_count = bridge.gui_direct_tx_count.load();
    const auto retry_no_more_deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1200);
    while (std::chrono::steady_clock::now() < retry_no_more_deadline) {
      ui->pollCompanion(0); lv_timer_handler();
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    require(bridge.gui_direct_tx_count.load() == retry_delivery_tx_count,
        "ACK after retry did not cancel future sends");
    peer_ui->syncQueuedMessages();
    require(peer_ui->messages().size() == 3 &&
            std::count_if(peer_ui->messages().begin(), peer_ui->messages().end(),
                [](const UiMessage& item) { return item.text == "dm-ack-after-retry"; }) == 1,
        "two attempts produced more than one visible receiving row");
    std::cerr << "DM_ACK case=ack_after_retry attempts=2 status=Retrying 2/8->Delivered receiver_rows=1\n";

    bridge.discardHeldAcks();
    bridge.hold_recipient_acks.store(true);
    tx_before = bridge.gui_direct_tx_count.load();
    ack_base = bridge.heldAckCount();
    const size_t earlier_attempt = send("dm-earlier-attempt-ack");
    pumpUntil([&] { return ui->messages()[earlier_attempt].state == "Retrying 2/8" &&
                           bridge.heldAckCount() >= ack_base + 2; }, 8,
        "second attempt was not pending for the earlier-attempt ACK test");
    require(bridge.injectHeldAck(ack_base), "could not inject the ACK from attempt one");
    pumpUntil([&] { return ui->messages()[earlier_attempt].state == "Delivered"; }, 3,
        "ACK from an earlier attempt did not deliver the original row");
    require(ui->messages().size() == earlier_attempt + 1,
        "earlier-attempt ACK created a duplicate outgoing history row");
    const size_t earlier_ack_tx_count = bridge.gui_direct_tx_count.load();
    const auto earlier_no_more_deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1200);
    while (std::chrono::steady_clock::now() < earlier_no_more_deadline) {
      ui->pollCompanion(0); lv_timer_handler();
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    require(bridge.gui_direct_tx_count.load() == earlier_ack_tx_count &&
            earlier_ack_tx_count - tx_before == 2,
        "earlier-attempt ACK failed to cancel retries while attempt two was pending");
    peer_ui->syncQueuedMessages();
    require(peer_ui->messages().size() == 4 &&
            std::count_if(peer_ui->messages().begin(), peer_ui->messages().end(),
                [](const UiMessage& item) { return item.text == "dm-earlier-attempt-ack"; }) == 1,
        "earlier-attempt ACK case created duplicate receiver rows");
    std::cerr << "DM_ACK case=earlier_attempt_while_retry_pending attempts=2 status=Delivered receiver_rows=1\n";

    bridge.discardHeldAcks();
    bridge.hold_recipient_acks.store(true);
    tx_before = bridge.gui_direct_tx_count.load();
    ack_base = bridge.heldAckCount();
    const size_t late = send("dm-late-ack");
    require(ui->messages()[late].state == "Waiting for confirmation",
        "Companion send response incorrectly confirmed recipient delivery");
    pumpUntil([&] { return bridge.heldAckCount() >= ack_base + 8; }, 35,
        "late-ACK case did not emit eight attempts");
    pumpUntil([&] { return ui->messages()[late].state == "No delivery confirmation"; }, 10,
        "late-ACK case did not first show No delivery confirmation after eight attempts");
    require(bridge.gui_direct_tx_count.load() - tx_before == 8,
        "late-ACK case did not make exactly eight attempts");
    require(bridge.injectHeldAck(ack_base), "could not replay recipient ACK through SimRadio");
    pumpUntil([&] { return ui->messages()[late].state == "Delivered"; }, 3,
        "matching late ACK did not update its original history row");
    require(ui->messages().size() == late + 1,
        "matching late ACK created a duplicate outgoing DM row");
    std::cerr << "DM_ACK case=late history_rows=" << ui->messages().size()
              << " attempts=8 status=No delivery confirmation->Delivered\n";

    bridge.discardHeldAcks();
    tx_before = bridge.gui_direct_tx_count.load();
    ack_base = bridge.heldAckCount();
    const size_t first = send("dm-outstanding-one");
    require(ui->messages()[first].state == "Waiting for confirmation",
        "first outstanding DM did not show Waiting for confirmation");
    const size_t second = send("dm-outstanding-two");
    require(ui->messages()[second].state == "Waiting for confirmation",
        "second outstanding DM did not show Waiting for confirmation");
    const auto both_ack_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (bridge.heldAckCount() < ack_base + 2 &&
           std::chrono::steady_clock::now() < both_ack_deadline)
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    require(bridge.heldAckCount() >= ack_base + 2,
        "both outstanding recipient ACKs were not captured");
    require(bridge.injectHeldAck(ack_base + 1), "could not inject second outstanding ACK");
    pumpUntil([&] { return ui->messages()[second].state == "Delivered"; }, 3,
        "second outstanding ACK did not update the second history row");
    require(ui->messages()[first].state != "Delivered",
        "second outstanding ACK updated the first DM row");
    require(bridge.injectHeldAck(ack_base), "could not inject first outstanding ACK");
    pumpUntil([&] { return ui->messages()[first].state == "Delivered"; }, 3,
        "first outstanding ACK did not update the first history row");
    const size_t final_rows = ui->messages().size();
    bridge.injectHeldAck(ack_base + 1); // duplicate ACK must be ignored by Companion
    ui->pollCompanion(20);
    require(ui->messages().size() == final_rows && ui->messages()[first].state == "Delivered" &&
            ui->messages()[second].state == "Delivered",
        "duplicate ACK changed DM row count or another message state");
    require(bridge.gui_direct_tx_count.load() - tx_before == 2,
        "two outstanding DMs did not each make exactly one initial attempt");
    peer_ui->syncQueuedMessages();
    require(peer_ui->messages().size() == 7,
        "receiver GUI did not de-duplicate the two one-attempt outstanding DMs correctly");
    std::cerr << "DM_ACK case=two_outstanding same_contact=1 ack_order=second_first"
              << " history_rows=" << final_rows
              << " first=Delivered second=Delivered duplicate_ack=ignored\n";
    ok = true;
  } catch (const std::exception& e) {
    std::cerr << "DM_ACK failed: " << e.what() << " logs=" << root << '\n';
  }
  bridge.close();
  kill(node_a, SIGTERM); kill(node_b, SIGTERM);
  int status = 0; waitpid(node_a, &status, 0); waitpid(node_b, &status, 0);
  for (int fd : {a_tx[0], a_rx[1], b_tx[0], b_rx[1]}) close(fd);
  return ok;
}
} // namespace

int main(int argc, char** argv) {
  if (argc < 2) { std::cerr << "usage: linux-lvgl-tcp-live-test SIM_COMPANION_BINARY\n"; return 2; }
  const char* temp_dir = std::getenv("TMPDIR");
  std::string temp_template = (temp_dir && *temp_dir ? temp_dir : "/tmp");
  if (temp_template.back() != '/') temp_template.push_back('/');
  temp_template += "meshcore-lvgl-live-XXXXXX";
  std::vector<char> temp_template_buf(temp_template.begin(), temp_template.end());
  temp_template_buf.push_back('\0');
  char* root_c = mkdtemp(temp_template_buf.data());
  if (!root_c) { std::cerr << "mkdtemp failed\n"; return 2; }
  const std::string root(root_c);
  const std::string node_a_dir = root + "/node-a";
  const std::string node_b_dir = root + "/node-b";
  std::filesystem::create_directories(node_a_dir);
  std::filesystem::create_directories(node_b_dir);
  int pipe_a_to_b[2], pipe_b_to_a[2];
  if (pipe(pipe_a_to_b) || pipe(pipe_b_to_a)) { std::cerr << "pipe failed\n"; return 2; }
  const int port_a = freePort(), port_b = freePort();
  pid_t node_a = startNode(argv[1], node_a_dir, port_a, pipe_a_to_b[1], pipe_b_to_a[0], pipe_a_to_b, pipe_b_to_a);
  pid_t node_b = startNode(argv[1], node_b_dir, port_b, pipe_b_to_a[1], pipe_a_to_b[0], pipe_a_to_b, pipe_b_to_a);
  close(pipe_a_to_b[0]); close(pipe_a_to_b[1]); close(pipe_b_to_a[0]); close(pipe_b_to_a[1]);

  int result = 0;
  try {
    require(node_a > 0 && node_b > 0, "failed to fork SimRadio Companion processes");
    require(createSimulatorDisplay(), "LVGL simulator display creation failed");
    std::string error;

    // Populate the receiver's official Companion queue while the GUI TCP
    // client is absent. The startup drain must discover it without a new
    // message arriving after the GUI handshake.
    TcpFrameTransport peer_transport;
    CompanionTools peer_client(peer_transport);
    std::vector<Channel> peer_channels;
    std::vector<uint8_t> peer_public_key;
    require(connectClient(peer_transport, peer_client, port_b, peer_channels, peer_public_key, error),
            "peer Companion handshake failed: " + error);
    require(peer_client.sendChannelMessage(0, "peer-queued-before-gui", 0x6a13efff, error, 3000),
            "peer pre-GUI channel send was not accepted: " + error);
    peer_transport.close();
    std::this_thread::sleep_for(std::chrono::milliseconds(250));

    TcpFrameTransport ui_transport;
    CompanionTools ui_client(ui_transport);
    std::vector<Channel> channels;
    std::vector<uint8_t> ui_public_key;
    require(connectClient(ui_transport, ui_client, port_a, channels, ui_public_key, error), "GUI Companion handshake failed: " + error);
    require(!channels.empty() && channels[0].index == 0, "SimRadio Companion has no channel 0");
    std::cerr << "LIVE_SMOKE handshake=ok channels=" << channels.size() << " first=" << channels[0].name << '\n';

    auto ui = std::make_unique<CompanionUi>(ui_client, channels, root + "/ui-state", ui_public_key);
    ui->setStatus("TCP connected");
    ui->syncQueuedMessages();
    require(containsText(ui->messages(), "peer-queued-before-gui") && ui->unreadCount(0) == 1,
            "GUI startup sync did not recover the queued pre-launch message");
    std::cerr << "LIVE_SMOKE startup_queue_sync=ok unread=1\n";
    ui->key(UiKey::Enter); // open first channel
    ui->key(UiKey::Tab); // focus composer
    const std::string outbound = "ui-live-to-peer";
    for (unsigned char c : outbound) ui->text(c);
    ui->key(UiKey::Send);
    const auto tx_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    while (std::chrono::steady_clock::now() < tx_deadline &&
           (ui->messages().size() < 2 || ui->messages()[1].state != "Sent")) {
      ui->pollCompanion(20);
      lv_timer_handler();
    }
    require(ui->draft().empty() && ui->messages().size() == 2 &&
            ui->messages()[1].state == "Sent", "GUI channel send did not reach local TX completion");

    // The other Companion process receives this actual MeshCore group packet
    // through the pipe-linked SimRadio radios, then exposes it through its
    // normal official Companion message queue.
    require(connectClient(peer_transport, peer_client, port_b, peer_channels, peer_public_key, error),
            "peer Companion reconnect failed: " + error);
    IncomingMessage peer_received; bool available = false;
    bool got_ui_message = false;
    const auto receive_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < receive_deadline) {
      require(peer_client.syncNextMessage(peer_received, available, error, 1000), "peer queue read failed: " + error);
      if (available) {
        std::cerr << "LIVE_SMOKE peer_queue channel=" << peer_received.channel
                  << " index=" << static_cast<unsigned>(peer_received.channel_index)
                  << " text=" << peer_received.text << '\n';
        if (peer_received.channel && peer_received.channel_index == 0 && peer_received.text.find(outbound) != std::string::npos) {
          got_ui_message = true;
          break;
        }
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    require(got_ui_message, "GUI outgoing message did not reach the second SimRadio Companion");
    std::cerr << "LIVE_SMOKE outgoing=accepted peer_received=ok\n";

    require(peer_client.sendChannelMessage(0, "peer-live-reply", 0x6a13f001, error, 3000),
            "peer channel reply was not accepted: " + error);
    peer_transport.close();
    const auto gui_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < gui_deadline && !containsText(ui->messages(), "peer-live-reply")) {
      ui->pollCompanion(20);
      lv_timer_handler();
    }
    require(containsText(ui->messages(), "peer-live-reply"), "GUI did not show peer message in the open channel conversation");
    require(saveSimulatorScreenshot(root + "/live-conversation.ppm"), "failed to capture live conversation screenshot");
    std::cerr << "LIVE_SMOKE incoming=shown_in_channel conversation=ok screenshot=" << root << "/live-conversation.ppm\n";

    // Close the UI TCP session, reconnect a fresh Companion client, and
    // reconstruct the UI from its app-owned state file.
    ui.reset();
    ui_transport.close();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    require(connectClient(peer_transport, peer_client, port_b, peer_channels, peer_public_key, error),
            "peer reconnect before GUI disconnect test failed: " + error);
    require(peer_client.sendChannelMessage(0, "peer-queued-during-gui-disconnect", 0x6a13f002,
                                           error, 3000),
            "peer reconnect-test message was not accepted: " + error);
    peer_transport.close();
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    TcpFrameTransport reconnect_transport;
    CompanionTools reconnect_client(reconnect_transport);
    std::vector<Channel> reconnect_channels;
    std::vector<uint8_t> reconnect_public_key;
    require(connectClient(reconnect_transport, reconnect_client, port_a, reconnect_channels, reconnect_public_key, error),
            "GUI Companion reconnect failed: " + error);
    CompanionUi restored_ui(reconnect_client, reconnect_channels, root + "/ui-state", reconnect_public_key);
    restored_ui.syncQueuedMessages();
    require(containsText(restored_ui.messages(), outbound) &&
            containsText(restored_ui.messages(), "peer-live-reply") &&
            containsText(restored_ui.messages(), "peer-queued-during-gui-disconnect") &&
            restored_ui.messages().size() == 4 && restored_ui.messages()[1].state == "Sent",
            "conversation was not restored after TCP reconnect");
    std::cerr << "LIVE_SMOKE reconnect=ok restored_messages=4 startup_and_reconnect_queues=drained tx_state=Sent\n";
  } catch (const std::exception& e) {
    std::cerr << "LIVE_SMOKE failed: " << e.what() << "\nlogs=" << root << '\n';
    result = 1;
  }

  if (node_a > 0) kill(node_a, SIGTERM);
  if (node_b > 0) kill(node_b, SIGTERM);
  int status = 0;
  if (node_a > 0) waitpid(node_a, &status, 0);
  if (node_b > 0) waitpid(node_b, &status, 0);
  if (result == 0 && !runRouteSimRadioCases(argv[1], root)) result = 1;
  if (result == 0 && !runDirectAckSimRadioCases(argv[1], root)) result = 1;
  if (result == 0) std::cerr << "LIVE_SMOKE result=PASS logs=" << root << '\n';
  return result;
}
