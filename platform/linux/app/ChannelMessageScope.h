#pragma once

#include "CompanionTools.h"
#include "ChannelHistoryStore.h"

#include <string>
#include <vector>

namespace meshcore_linux {

struct KnownFloodScope {
  std::string name;
  std::vector<uint8_t> key;
};

enum class ChannelScopeState { MissingRx, Unscoped, Confirmed, Unknown, Ambiguous };

struct ChannelScopeResolution {
  ChannelScopeState state = ChannelScopeState::MissingRx;
  std::string scope;
  bool has_route = false;
  uint8_t path_len = 0xff;
  std::vector<uint8_t> hop_hashes;
  std::vector<StoredMessageRoute> routes;
  std::vector<uint8_t> payload_identity;
  bool payload_identity_unambiguous = false;
  // Indices in the supplied RX frame sequence that exactly matched this
  // message. Callers consume these so a later identical message cannot reuse
  // a stale packet association.
  std::vector<size_t> matching_rx_frames;
};

struct ChannelRouteObservation {
  uint8_t channel_index = 0xff;
  uint32_t sender_timestamp = 0;
  std::string text;
  std::vector<uint8_t> payload_identity;
  StoredMessageRoute route;
};

bool decodeIncomingChannelRoute(const std::vector<Channel>& channels,
                                const RxLogFrame& rx_log,
                                ChannelRouteObservation& observation);

// Match Companion 0x88 raw-RX events to an incoming queued channel message by
// channel, sender timestamp and decrypted text. A scope is returned only when
// every matching packet resolves to the same unique locally-known key.
ChannelScopeResolution resolveIncomingChannelScopeWithRxMetadata(
    const std::vector<Channel>& channels,
    const std::vector<RxLogFrame>& rx_log_frames,
    uint8_t channel_index, uint32_t sender_timestamp, const std::string& text,
    const std::vector<KnownFloodScope>& known_scopes);

// Test and legacy helper for frames without receive-time metadata.
ChannelScopeResolution resolveIncomingChannelScope(
    const std::vector<Channel>& channels,
    const std::vector<std::vector<uint8_t>>& rx_log_frames,
    uint8_t channel_index, uint32_t sender_timestamp, const std::string& text,
    const std::vector<KnownFloodScope>& known_scopes);

} // namespace meshcore_linux
