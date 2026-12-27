#include "ChannelMessageScope.h"

#include "AES.h"
#include "SHA256.h"

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <chrono>

namespace meshcore_linux {
namespace {
constexpr uint8_t kRxLogData = 0x88;
constexpr uint8_t kGroupTextPayload = 5;
constexpr size_t kAesBlockSize = 16;

uint16_t readU16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t readU32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

struct ParsedChannelPacket {
  uint8_t route = 0xff;
  uint8_t payload_type = 0xff;
  uint8_t channel_hash = 0;
  uint16_t transport_code = 0;
  bool has_transport_code = false;
  uint8_t channel_index = 0xff;
  uint32_t timestamp = 0;
  std::string text;
  std::vector<uint8_t> payload;
  uint8_t path_len = 0xff;
  std::vector<uint8_t> hop_hashes;
};

bool decodeChannelPacket(const std::vector<uint8_t>& raw,
                         const std::vector<Channel>& channels,
                         ParsedChannelPacket& decoded) {
  if (raw.size() < 3) return false;
  const uint8_t header = raw[0];
  decoded.route = header & 0x03;
  decoded.payload_type = (header >> 2) & 0x0f;
  if (decoded.payload_type != kGroupTextPayload) return false;

  size_t offset = 1;
  decoded.has_transport_code = decoded.route == 0 || decoded.route == 3;
  if (decoded.has_transport_code) {
    if (raw.size() - offset < 5) return false;
    decoded.transport_code = readU16(raw.data() + offset);
    offset += 4; // Both transport codes precede the path byte.
  }
  if (offset >= raw.size()) return false;
  const uint8_t path = raw[offset++];
  decoded.path_len = path;
  const size_t path_bytes = static_cast<size_t>(path & 0x3f) *
      (static_cast<size_t>(path >> 6) + 1);
  if (path_bytes > 64 || path_bytes > raw.size() - offset) return false;
  decoded.hop_hashes.assign(raw.begin() + static_cast<std::ptrdiff_t>(offset),
                            raw.begin() + static_cast<std::ptrdiff_t>(offset + path_bytes));
  offset += path_bytes;
  if (raw.size() - offset < 1 + 2 + kAesBlockSize) return false;

  decoded.channel_hash = raw[offset++];
  const uint8_t* mac = raw.data() + offset;
  offset += 2;
  const size_t cipher_len = raw.size() - offset;
  if (cipher_len == 0 || cipher_len % kAesBlockSize != 0) return false;
  // `offset` is past the channel hash and two-byte cipher MAC; rewind to the
  // beginning of the packet payload used by the transport-code HMAC.
  decoded.payload.assign(raw.begin() + static_cast<std::ptrdiff_t>(offset - 3), raw.end());

  // The one-byte channel hash is SHA-256(channel secret)[0]. Verify the
  // message MAC before decrypting; a hash collision alone is not a match.
  struct DecryptedMatch {
    uint8_t channel_index;
    uint32_t timestamp;
    std::string text;
  };
  std::vector<DecryptedMatch> matches;
  for (const auto& channel : channels) {
    if (channel.secret.size() != 16) continue;
    SHA256 key_hash;
    std::array<uint8_t, SHA256::HASH_SIZE> channel_digest{};
    key_hash.update(channel.secret.data(), channel.secret.size());
    key_hash.finalize(channel_digest.data(), channel_digest.size());
    if (channel_digest[0] != decoded.channel_hash) continue;

    SHA256 hmac;
    std::array<uint8_t, 2> expected_mac{};
    hmac.resetHMAC(channel.secret.data(), channel.secret.size());
    hmac.update(raw.data() + offset, cipher_len);
    hmac.finalizeHMAC(channel.secret.data(), channel.secret.size(),
                      expected_mac.data(), expected_mac.size());
    if (!std::equal(expected_mac.begin(), expected_mac.end(), mac)) continue;

    std::vector<uint8_t> plaintext(cipher_len);
    AES128 aes;
    if (!aes.setKey(channel.secret.data(), channel.secret.size())) continue;
    for (size_t block = 0; block < cipher_len; block += kAesBlockSize)
      aes.decryptBlock(plaintext.data() + block, raw.data() + offset + block);
    if (plaintext.size() < 5 || (plaintext[4] >> 2) != 0) continue;

    size_t text_end = plaintext.size();
    while (text_end > 5 && plaintext[text_end - 1] == 0) --text_end;
    DecryptedMatch match{channel.index, readU32(plaintext.data()),
        std::string(reinterpret_cast<const char*>(plaintext.data() + 5), text_end - 5)};
    matches.push_back(std::move(match));
  }

  // A raw packet that decrypts through two configured channels cannot be
  // tied to one Companion channel slot, even if its plaintext is identical.
  if (matches.size() != 1) return false;
  decoded.channel_index = matches.front().channel_index;
  decoded.timestamp = matches.front().timestamp;
  decoded.text = std::move(matches.front().text);
  return true;
}

uint16_t calculateTransportCode(const KnownFloodScope& scope,
                                const ParsedChannelPacket& packet) {
  if (scope.key.size() != 16) return 0;
  SHA256 hmac;
  std::array<uint8_t, 2> digest{};
  hmac.resetHMAC(scope.key.data(), scope.key.size());
  hmac.update(&packet.payload_type, 1);
  hmac.update(packet.payload.data(), packet.payload.size());
  hmac.finalizeHMAC(scope.key.data(), scope.key.size(), digest.data(), digest.size());
  uint16_t code = readU16(digest.data());
  if (code == 0) ++code;
  else if (code == 0xffff) --code;
  return code;
}

ChannelScopeResolution classify(const ParsedChannelPacket& packet,
                                const std::vector<KnownFloodScope>& known_scopes) {
  ChannelScopeResolution result;
  if (!packet.has_transport_code) {
    result.state = packet.route == 1 ? ChannelScopeState::Unscoped : ChannelScopeState::Unknown;
    return result;
  }
  // A region may be present under both spellings in old GUI settings:
  // repeaters return `name`, while older discovery code stored `#name`.
  // Those aliases have the same MeshCore auto-region key and must count as
  // one match, otherwise a valid packet is incorrectly classified ambiguous.
  std::vector<const KnownFloodScope*> matches;
  for (const auto& known : known_scopes) {
    if (known.name.empty() || known.key.size() != 16) continue;
    if (calculateTransportCode(known, packet) != packet.transport_code) continue;
    const auto same_key = std::find_if(matches.begin(), matches.end(), [&](const auto* match) {
      return match->key == known.key;
    });
    if (same_key == matches.end()) matches.push_back(&known);
  }
  if (matches.size() == 1) {
    result.state = ChannelScopeState::Confirmed;
    result.scope = matches.front()->name;
    // `#` is the auto-region key convention, not part of the scope name
    // shown by MeshCore clients. Keep legacy saved labels readable while
    // displaying the same region name as the official mobile app.
    if (!result.scope.empty() && result.scope.front() == '#')
      result.scope.erase(result.scope.begin());
  } else if (matches.size() > 1) {
    result.state = ChannelScopeState::Ambiguous;
  } else {
    result.state = ChannelScopeState::Unknown;
  }
  return result;
}

} // namespace

ChannelScopeResolution resolveIncomingChannelScopeWithRxMetadata(
    const std::vector<Channel>& channels,
    const std::vector<RxLogFrame>& rx_log_frames,
    uint8_t channel_index, uint32_t sender_timestamp, const std::string& text,
    const std::vector<KnownFloodScope>& known_scopes) {
  std::vector<ChannelScopeResolution> associated;
  std::vector<std::vector<uint8_t>> associated_payloads;
  std::vector<ParsedChannelPacket> associated_packets;
  std::vector<StoredMessageRoute> route_candidates;
  std::vector<size_t> matching_frames;
  size_t first_matching_frame = std::numeric_limits<size_t>::max();
  bool same_rf_packet = true;
  for (size_t frame_index = 0; frame_index < rx_log_frames.size(); ++frame_index) {
    const auto& frame = rx_log_frames[frame_index].frame;
    if (frame.size() < 4 || frame[0] != kRxLogData) continue;
    const std::vector<uint8_t> raw(frame.begin() + 3, frame.end());
    ParsedChannelPacket packet;
    if (!decodeChannelPacket(raw, channels, packet)) continue;
    if (packet.timestamp != sender_timestamp || packet.text != text ||
        packet.channel_index != channel_index) continue;
    auto classified = classify(packet, known_scopes);
    associated.push_back(std::move(classified));
    associated_payloads.push_back(packet.payload);
    StoredMessageRoute observed_route;
    observed_route.path_len = packet.path_len;
    observed_route.hop_hashes = packet.hop_hashes;
    observed_route.has_snr = true;
    observed_route.snr_quarters = static_cast<int8_t>(frame[1]);
    observed_route.last_seen_epoch_ms = rx_log_frames[frame_index].received_epoch_ms;
    if (observed_route.last_seen_epoch_ms == 0) {
      const auto epoch = std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch()).count();
      observed_route.last_seen_epoch_ms = static_cast<uint64_t>(std::max<int64_t>(0, epoch));
    }
    auto same_path = std::find_if(route_candidates.begin(), route_candidates.end(),
        [&](const StoredMessageRoute& route) {
          return route.path_len == observed_route.path_len &&
              route.hop_hashes == observed_route.hop_hashes;
        });
    if (same_path == route_candidates.end()) route_candidates.push_back(std::move(observed_route));
    else if (observed_route.last_seen_epoch_ms >= same_path->last_seen_epoch_ms)
      *same_path = std::move(observed_route);
    if (first_matching_frame == std::numeric_limits<size_t>::max()) {
      first_matching_frame = frame_index;
    } else {
      const auto& first_frame = rx_log_frames[first_matching_frame];
      same_rf_packet = same_rf_packet && first_frame.frame.size() >= 3 &&
          first_frame.frame.size() - 3 == raw.size() &&
          std::equal(raw.begin(), raw.end(), first_frame.frame.begin() + 3);
    }
    associated_packets.push_back(std::move(packet));
    matching_frames.push_back(frame_index);
  }
  if (associated.empty()) {
    ChannelScopeResolution missing;
    missing.state = ChannelScopeState::MissingRx;
    return missing;
  }

  // meshcore_py keeps RX records in arrival order and findLogChannelMsg()
  // searches channels_log in reverse, so repeated copies of the same packet
  // payload use the newest correlated RX record. Match that behavior only
  // when the packet payloads are identical. Its message hash omits attempt
  // bits; two different payloads can therefore share channel/timestamp/text,
  // and a reverse lookup can attach the wrong scope. In that case preserve
  // the label as unknown rather than choosing an unprovable association.
  ChannelScopeResolution result = associated.back();
  result.routes = std::move(route_candidates);
  std::stable_sort(result.routes.begin(), result.routes.end(),
      [](const StoredMessageRoute& a, const StoredMessageRoute& b) {
        return a.last_seen_epoch_ms > b.last_seen_epoch_ms;
      });
  const auto& selected_packet = associated_packets.back();
  result.payload_identity_unambiguous = std::all_of(associated_payloads.begin(),
      associated_payloads.end(), [&](const std::vector<uint8_t>& payload) {
        return payload == associated_payloads.back();
      });
  if (result.payload_identity_unambiguous) result.payload_identity = associated_payloads.back();
  else result.routes.clear();
  if (same_rf_packet) {
    result.has_route = true;
    result.path_len = selected_packet.path_len;
    result.hop_hashes = selected_packet.hop_hashes;
  }
  for (size_t i = 0; i + 1 < associated.size(); ++i) {
    if (associated_payloads[i] != associated_payloads.back() &&
        (associated[i].state != result.state || associated[i].scope != result.scope)) {
      result.state = ChannelScopeState::Ambiguous;
      result.scope.clear();
      break;
    }
  }
  result.matching_rx_frames = std::move(matching_frames);
  return result;
}

bool decodeIncomingChannelRoute(const std::vector<Channel>& channels,
                                const RxLogFrame& rx_log,
                                ChannelRouteObservation& observation) {
  observation = {};
  const auto& frame = rx_log.frame;
  if (frame.size() < 4 || frame[0] != kRxLogData) return false;
  ParsedChannelPacket packet;
  if (!decodeChannelPacket(std::vector<uint8_t>(frame.begin() + 3, frame.end()),
                           channels, packet)) return false;
  observation.channel_index = packet.channel_index;
  observation.sender_timestamp = packet.timestamp;
  observation.text = std::move(packet.text);
  observation.payload_identity = std::move(packet.payload);
  observation.route.path_len = packet.path_len;
  observation.route.hop_hashes = std::move(packet.hop_hashes);
  observation.route.has_snr = true;
  observation.route.snr_quarters = static_cast<int8_t>(frame[1]);
  observation.route.last_seen_epoch_ms = rx_log.received_epoch_ms;
  if (observation.route.last_seen_epoch_ms == 0) {
    const auto epoch = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    observation.route.last_seen_epoch_ms = static_cast<uint64_t>(std::max<int64_t>(0, epoch));
  }
  return true;
}

ChannelScopeResolution resolveIncomingChannelScope(
    const std::vector<Channel>& channels,
    const std::vector<std::vector<uint8_t>>& rx_log_frames,
    uint8_t channel_index, uint32_t sender_timestamp, const std::string& text,
    const std::vector<KnownFloodScope>& known_scopes) {
  std::vector<RxLogFrame> received;
  received.reserve(rx_log_frames.size());
  const auto steady_now = std::chrono::steady_clock::now();
  const auto epoch = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::system_clock::now().time_since_epoch()).count();
  for (const auto& frame : rx_log_frames)
    received.push_back({frame, steady_now, static_cast<uint64_t>(std::max<int64_t>(0, epoch))});
  return resolveIncomingChannelScopeWithRxMetadata(channels, received, channel_index,
      sender_timestamp, text, known_scopes);
}

} // namespace meshcore_linux
