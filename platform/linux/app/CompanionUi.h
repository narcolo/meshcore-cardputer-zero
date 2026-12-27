#pragma once

#include "CompanionTools.h"
#include "AppVersion.h"
#include "ChannelHistoryStore.h"
#include "ChannelRegionStore.h"
#include "ChannelMentions.h"
#include "ChannelMessageScope.h"
#include "CompactStatusHeader.h"
#include "DisplaySleepControl.h"
#include "DirectMessageHistoryStore.h"
#include "KeyboardLayoutStore.h"
#include "KnownFloodScopeStore.h"
#include "LanguageStore.h"
#include "ThemeStore.h"
#include "VisualAlertStore.h"
#include "../audio/IncomingChimeSettings.h"
#include "RepeaterLoginStore.h"
#include <lvgl.h>

#include <deque>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace meshcore_linux {

enum class UiScreen { Channels, ChannelManagement, Contacts, Tools, RepeaterDiscovery, ContactActions, ContactRoute, RepeaterLogin,
                      RepeaterPassword, LoginTimeoutActions, ResetPathConfirm,
                      RepeaterStatus, RepeaterNeighbours, GnssStatus, SharePositionDestinations,
                      SharePositionConfirm, SharePositionWaiting, SharePositionResult,
                      AdvertLocationChoice, AdvertLocationWaiting, AdvertLocationFallback,
                      Conversation, ChannelSettings, ChannelRegionPicker,
                      Service, CompanionMenu, GpsMenu, AlertsSettings,
                      RadioSetupMenu, RadioProfileOptions,
                      RadioSetupName, RadioSetupProfiles,
                      RadioSetupPathHash, RadioSetupScope, RadioScopeRemoveConfirm, RadioSetupManualScope,
                      RadioSetupDiscoveryConfirm, RadioSetupDiscoveryResults,
                      RadioSetupReview, RadioSetupResult, RadioProfileEditor,
                      RadioProfileConfirm, RadioProfileResult, KeyboardSettings,
                      KeyboardShortcuts,
                      LanguageSettings, ThemeSettings, About, MessageRouteList,
                      MessageRoute };
enum class UiKey { Up, Down, Left, Right, Enter, Send, Back, Backspace, Delete, Tab, PageUp, PageDown, Home, End, Actions, Service, Refresh, ViewRoute };
enum class ServiceAction { None, Start, Stop, Enable, Disable };
enum class RepeaterDiscoveryState { Idle, Scanning, Results, NoReplies, CommandError };
enum class ChannelManagementState { AddTypeChoice, NameEntry, PrivateKeyChoice,
                                   SharedKeyEntry, GeneratedKey, RemoveConfirm, Notice };

struct IncomingMessageTarget {
  bool direct = false;
  uint8_t channel_index = 0;
  std::string contact_public_key;
  size_t message_index = 0;
  std::string title;
  std::string preview;
};

struct UiMessage {
  std::string text;
  std::string state;
  std::string sender;
  bool outgoing = false;
  uint32_t timestamp = 0;
  uint8_t path_len = 0xff;
  uint32_t received_timestamp = 0;
  uint64_t diagnostic_id = 0;
  std::string scope;
  bool has_route = false;
  uint8_t route_path_len = 0xff;
  std::vector<uint8_t> hop_hashes;
  std::vector<StoredMessageRoute> routes;
};

struct SharePositionDestination {
  bool channel = false;
  uint8_t channel_index = 0;
  std::string public_key;
  std::string name;
};

// Render the built-in Public channel without a hashtag and preserve all other
// channel/contact names as stored.
std::string sharePositionDestinationLabel(const SharePositionDestination& destination);

struct RadioScopeChoice {
  std::string name;
  std::vector<uint8_t> key;
  std::vector<std::string> repeaters;
};

struct RadioScopeTarget {
  std::vector<uint8_t> public_key;
  std::string name;
};

class CompanionUi {
 public:
  CompanionUi(CompanionTools& companion, std::vector<Channel> channels,
              std::string state_directory = {},
              std::vector<uint8_t> companion_public_key = {},
              std::string known_scope_store_path = {});
  ~CompanionUi();
  CompanionUi(const CompanionUi&) = delete;
  CompanionUi& operator=(const CompanionUi&) = delete;

  void key(UiKey key);
  void text(uint32_t codepoint);
  void pollCompanion(int timeout_ms = 1);
  // Pull all messages already queued by Companion after startup or reconnect;
  // this does not depend on a PUSH_CODE_MSG_WAITING event.
  void syncQueuedMessages();
  void setConnectionError(const std::string& error);
  void setChannels(std::vector<Channel> channels);
  void setChannelSlotCount(uint8_t count) { channel_slot_count_ = count; }
  void setContacts(std::vector<Contact> contacts);
  bool setCompanionPublicKey(const std::vector<uint8_t>& public_key);
  void setLocalNodeName(std::string node_name);
  void setKnownFloodScope(std::string name, std::vector<uint8_t> key);
  void setStatus(const std::string& status);
  void updateStatusHeader(bool companion_ready);
  void setStatusHeaderForTest(const CompactStatusSnapshot& snapshot);
  void expireRepeaterDiscoveryForTest();
  bool statusHeaderReadyForTest() const {
    return status_header_ && status_header_->companionReady();
  }
  bool serviceSelectionVisibleForTest() const {
    if (screen_ != UiScreen::Service || !content_) return false;
    const int row_y = 1 + static_cast<int>(service_selection_) * 26 -
        static_cast<int>(lv_obj_get_scroll_y(content_));
    return row_y >= 0 && row_y + 25 <= lv_obj_get_height(content_);
  }
  size_t toolsSelectionForTest() const { return tools_selection_; }
  size_t shareDestinationCountForTest() const { return share_destinations_.size(); }
  size_t shareDestinationSelectionForTest() const { return share_destination_selection_; }
  size_t shareConfirmSelectionForTest() const { return share_confirm_selection_; }
  bool shareActiveForTest() const { return share_active_; }
  bool shareTemporaryGpsForTest() const { return share_temporary_gps_; }
  const std::string& shareResultForTest() const { return share_result_key_; }
  void expireShareWaitForTest() {
    share_deadline_ = std::chrono::steady_clock::now();
    pollCompanion(0);
  }
  void pollShareNowForTest() {
    share_next_poll_ = std::chrono::steady_clock::now();
    pollCompanion(0);
  }
  size_t advertLocationSelectionForTest() const { return advert_location_selection_; }
  size_t advertFallbackSelectionForTest() const { return advert_fallback_selection_; }
  bool advertLocationActiveForTest() const { return advert_location_active_; }
  bool advertTemporaryGpsForTest() const { return advert_temporary_gps_; }
  void expireAdvertLocationForTest() {
    advert_location_deadline_ = std::chrono::steady_clock::now();
    pollCompanion(0);
  }
  void pollAdvertLocationNowForTest() {
    advert_next_poll_ = std::chrono::steady_clock::now();
    pollCompanion(0);
  }
  const std::optional<GnssStatus>& gnssStatusForTest() const { return gnss_status_; }
  const std::string& toolsResultForTest() const { return tools_result_key_; }
  // Returns whether the display was asleep before the callback handled activity.
  void setIncomingMessageActivityCallback(std::function<bool(const char*)> callback) {
    incoming_message_activity_ = [callback = std::move(callback)](const char* reason, bool wake) {
      if (!callback) return false;
      if (wake) return callback(reason);
      return false;
    };
  }
  void setIncomingMessageAlertCallback(std::function<bool(const char*, bool)> callback) {
    incoming_message_activity_ = std::move(callback);
  }
  void setIncomingMessageWakeCallback(std::function<bool(const char*)> callback) {
    setIncomingMessageActivityCallback(std::move(callback));
  }
  bool incomingNotificationActive() const { return incoming_notification_.has_value(); }
  bool incomingNotificationActiveForTest() const { return incoming_notification_.has_value(); }
  std::chrono::steady_clock::time_point incomingNotificationDeadlineForTest() const {
    return incoming_notification_deadline_;
  }
  size_t incomingNotificationBurstCountForTest() const { return incoming_notification_burst_count_; }
  size_t incomingNotificationMessageIndexForTest() const {
    return incoming_notification_ ? incoming_notification_->message_index : 0;
  }
  size_t composerCursorForTest() const {
    return textarea_ ? static_cast<size_t>(lv_textarea_get_cursor_pos(textarea_)) : 0;
  }
  const std::string& incomingNotificationTitleForTest() const {
    return incoming_notification_title_for_test_;
  }
  const std::string& incomingNotificationPreviewForTest() const {
    return incoming_notification_preview_for_test_;
  }
  void expireIncomingNotificationForTest() {
    incoming_notification_deadline_ = std::chrono::steady_clock::now();
    pollCompanion(0);
  }
  bool composerFocused() const { return composer_focused_; }
  const std::string& loginStatus() const { return login_status_; }
  bool textEntryFocused() const { return (screen_ == UiScreen::Conversation && composer_focused_) ||
      (screen_ == UiScreen::RepeaterPassword && !login_custom_remember_focus_) ||
      (screen_ == UiScreen::RadioProfileEditor && radio_profile_field_editing_) ||
      (screen_ == UiScreen::ChannelManagement &&
       (channel_management_state_ == ChannelManagementState::NameEntry ||
        channel_management_state_ == ChannelManagementState::SharedKeyEntry)) ||
      screen_ == UiScreen::RadioSetupName || screen_ == UiScreen::RadioSetupManualScope; }
  KeyboardLayout keyboardLayout() const { return keyboard_layout_; }
  UiLanguage language() const { return language_; }
  size_t languageSelection() const { return language_selection_; }
  UiTheme theme() const { return theme_; }
  size_t themeSelection() const { return theme_selection_; }
  size_t serviceSelectionForTest() const { return service_selection_; }
  int32_t keyboardShortcutsScrollForTest() const {
    return screen_ == UiScreen::KeyboardShortcuts && content_ ? lv_obj_get_scroll_y(content_) : -1;
  }
  int32_t keyboardShortcutsScrollBottomForTest() const {
    return screen_ == UiScreen::KeyboardShortcuts && content_
        ? lv_obj_get_scroll_y(content_) + lv_obj_get_scroll_bottom(content_) : -1;
  }
  bool keyboardShortcutsLabelVisibleForTest(const std::string& text) const {
    if (screen_ != UiScreen::KeyboardShortcuts || !content_) return false;
    lv_area_t viewport{};
    lv_obj_get_coords(content_, &viewport);
    for (uint32_t i = 0; i < lv_obj_get_child_count(content_); ++i) {
      lv_obj_t* child = lv_obj_get_child(content_, i);
      const char* key = static_cast<const char*>(lv_obj_get_user_data(child));
      const bool matches = key && text == uiText(language_, key);
      if (!matches && !lv_obj_check_type(child, &lv_label_class)) continue;
      const char* value = lv_obj_check_type(child, &lv_label_class)
          ? lv_label_get_text(child) : nullptr;
      if (!matches && (!value || text != value)) continue;
      lv_area_t area{};
      lv_obj_get_coords(child, &area);
      return area.y1 >= viewport.y1 && area.y2 <= viewport.y2 && area.y2 < 143;
    }
    return false;
  }
  bool keyboardShortcutsBodyUses16PxForTest() const {
    if (screen_ != UiScreen::KeyboardShortcuts || !content_) return false;
    size_t body_count = 0;
    for (uint32_t i = 0; i < lv_obj_get_child_count(content_); ++i) {
      lv_obj_t* child = lv_obj_get_child(content_, i);
      if (!lv_obj_check_type(child, &lv_spangroup_class)) continue;
      ++body_count;
      if (lv_obj_get_style_text_font(child, LV_PART_MAIN) != &lv_font_montserrat_16)
        return false;
    }
    return body_count > 0;
  }
  bool keyboardShortcutsHasWrappedDescriptionForTest() const {
    if (screen_ != UiScreen::KeyboardShortcuts || !content_) return false;
    for (uint32_t i = 0; i < lv_obj_get_child_count(content_); ++i) {
      lv_obj_t* child = lv_obj_get_child(content_, i);
      if (lv_obj_check_type(child, &lv_spangroup_class) &&
          lv_obj_get_height(child) > lv_spangroup_get_max_line_height(child)) return true;
    }
    return false;
  }
  bool keyboardShortcutsHighlightsUseThemeAccentForTest() const {
    if (screen_ != UiScreen::KeyboardShortcuts || !content_) return false;
    const lv_color_t expected = lv_color_hex(uiPalette(theme_).accent);
    size_t marked_lines = 0;
    for (uint32_t i = 0; i < lv_obj_get_child_count(content_); ++i) {
      lv_obj_t* child = lv_obj_get_child(content_, i);
      if (!lv_obj_check_type(child, &lv_spangroup_class)) continue;
      const char* key = static_cast<const char*>(lv_obj_get_user_data(child));
      if (!key) return false;
      const std::string text = uiText(language_, key);
      size_t expected_marks = 0;
      size_t pos = 0;
      while ((pos = text.find("[[", pos)) != std::string::npos) {
        ++expected_marks;
        pos += 2;
      }
      if (expected_marks == 0) continue;
      size_t colored_spans = 0;
      for (uint32_t span_index = 0; span_index < lv_spangroup_get_span_count(child);
           ++span_index) {
        const lv_span_t* span = lv_spangroup_get_child(child, static_cast<int32_t>(span_index));
        lv_style_value_t color{};
        if (span && lv_style_get_prop(lv_span_get_style(const_cast<lv_span_t*>(span)),
              LV_STYLE_TEXT_COLOR, &color) == LV_STYLE_RES_FOUND &&
            lv_color_to_u32(color.color) == lv_color_to_u32(expected)) {
          ++colored_spans;
        }
      }
      if (colored_spans < expected_marks) return false;
      ++marked_lines;
    }
    return marked_lines > 0;
  }
  size_t companionMenuSelectionForTest() const { return companion_menu_selection_; }
  size_t gpsMenuSelectionForTest() const { return gps_menu_selection_; }
  size_t radioSetupMenuSelectionForTest() const { return radio_setup_menu_selection_; }
  void setAppVersionForTest(std::string version) { app_version_ = std::move(version); }
  const std::string& appVersion() const { return app_version_; }
  const std::string& languageStatus() const { return language_status_; }
  size_t keyboardLayoutSelection() const { return keyboard_layout_selection_; }
  const std::string& keyboardLayoutStatus() const { return keyboard_layout_status_; }
  UiScreen screen() const { return screen_; }
  lv_obj_t* rootForTest() const { return root_; }
  uint64_t renderGeneration() const { return render_generation_; }
  uint32_t rootChildCountForTest() const { return root_ ? lv_obj_get_child_count(root_) : 0; }
  std::string pageTitleForTest() const {
    return status_header_ ? status_header_->pageTitleForTest() : std::string{};
  }
  size_t selectedChannel() const { return selected_channel_; }
  size_t channelOffset() const { return channel_offset_; }
  size_t selectedContact() const { return selected_contact_; }
  size_t contactOffset() const { return contact_offset_; }
  const std::vector<Contact>& contacts() const { return contacts_; }
  size_t messageOffset() const { return message_offset_; }
  const std::string& statusForTest() const { return status_; }
  std::string channelRegionForTest(size_t index) const;
  bool channelRegionMissingForTest(size_t index) const;
  bool channelVisualAlertsOffForTest(size_t index) const;
  bool channelAlertHintWrapsForTest() const;
  bool visualAlertPopupsForTest() const { return visual_alert_settings_.popups; }
  bool visualAlertWakeForTest() const { return visual_alert_settings_.wake_screen; }
  meshcore_linux::audio::IncomingSoundMode incomingSoundModeForTest() const {
    return incoming_sound_mode_;
  }
  const std::string& incomingSoundSettingsPathForTest() const {
    return incoming_chime_settings_store_.path();
  }
  std::string effectiveChannelRegionForTest() const;
  std::string headerRegionForTest() const;
  size_t channelRegionPickerSelectionForTest() const { return channel_region_selection_; }
  bool composerFocusedForTest() const { return composer_focused_; }
  size_t channelHistoryMessageCountForTest() const { return messageCount(); }
  const std::string& draftForTest() const { return draft_; }
  std::string outgoingMessageStatusForTest(size_t index) const {
    return index < messageCount() ? outgoingChannelStatus(messageAt(index)) : std::string();
  }
  size_t selectedMessage() const { return selected_message_; }
  bool messageDetailOpen() const { return message_detail_open_; }
  bool detailHintVisible() const { return detail_hint_visible_; }
  int32_t detailScrollPosition() const;
  int32_t routeScrollPositionForTest() const {
    return screen_ == UiScreen::MessageRoute && content_ ? lv_obj_get_scroll_y(content_) : 0;
  }
  int32_t routeListScrollPositionForTest() const {
    return screen_ == UiScreen::MessageRouteList && content_ ? lv_obj_get_scroll_y(content_) : 0;
  }
  size_t selectedMessageRouteForTest() const { return message_route_selected_; }
  size_t selectedMessageRouteCountForTest() const;
  size_t receivedRxLogCountForTest() const { return received_rx_log_count_; }
  const std::deque<RxLogFrame>& channelRxLogFramesForTest() const { return channel_rx_logs_; }
  void setSendTimestampForTest(uint32_t timestamp) { send_timestamp_override_for_test_ = timestamp; }
  int composerHeight() const { return composer_height_; }
  int32_t editorScrollPosition() const { return textarea_ ? lv_obj_get_scroll_y(textarea_) : 0; }
  int32_t radioTextEntryVerticalScrollForTest() const {
    return (textarea_ && (screen_ == UiScreen::RadioSetupName ||
                          screen_ == UiScreen::RadioSetupManualScope))
        ? lv_obj_get_scroll_y(textarea_) : -1;
  }
  bool radioTextEntryLabelFitsForTest() const {
    if (!textarea_ || (screen_ != UiScreen::RadioSetupName &&
                       screen_ != UiScreen::RadioSetupManualScope)) return false;
    lv_area_t field{}, text{};
    lv_obj_get_coords(textarea_, &field);
    lv_obj_get_coords(lv_textarea_get_label(textarea_), &text);
    return text.y1 >= field.y1 + 2 && text.y2 <= field.y2 - 2;
  }
  bool singleLineInputLabelFitsForTest() const {
    if (!textarea_ || !((screen_ == UiScreen::ChannelManagement &&
          (channel_management_state_ == ChannelManagementState::NameEntry ||
           channel_management_state_ == ChannelManagementState::SharedKeyEntry)) ||
          screen_ == UiScreen::RepeaterPassword || screen_ == UiScreen::RadioSetupName ||
          screen_ == UiScreen::RadioSetupManualScope)) return false;
    lv_area_t field{}, text{};
    lv_obj_get_coords(textarea_, &field);
    lv_obj_get_coords(lv_textarea_get_label(textarea_), &text);
    return text.y1 >= field.y1 + 2 && text.y2 <= field.y2 - 2;
  }
  uint32_t editorCursorPosition() const {
    return textarea_ ? lv_textarea_get_cursor_pos(textarea_) : 0;
  }
  size_t messagePayloadByteCount() const;
  size_t messagePayloadByteLimit() const;
  size_t messageDraftByteLimit() const;
  size_t messagePayloadBytesRemaining() const;
  size_t messagePayloadBytesOver() const;
  bool messageMentionsLocalName(size_t index) const;
  size_t unreadCount(uint8_t channel_index) const {
    const auto found = unread_.find(channel_index);
    return found == unread_.end() ? 0 : found->second;
  }
  const std::string& draft() const { return draft_; }
  const std::string& status() const { return status_; }
  const std::vector<UiMessage>& messages() const;
  size_t messagePageLoadsForTest() const { return message_page_loads_; }
  void showComposerForTest();
  void setServiceState(const std::string& state, bool running, bool autostart,
                       bool operation_busy, bool controls_busy = false);
  ServiceAction takeServiceAction();
  size_t contactActionSelection() const { return contact_action_selection_; }
  size_t contactActionOffset() const { return contact_action_offset_; }
  size_t loginOptionSelection() const { return login_option_selection_; }
  size_t routeOffset() const { return route_offset_; }
  const SavedAdvertPath& savedAdvertPath() const { return saved_advert_path_; }
  AdvertPathLookup routeLookup() const { return route_lookup_; }
  const std::string& routeMessage() const { return route_message_; }
  const RepeaterStatus& repeaterStatus() const { return repeater_status_data_; }
  bool repeaterStatusHasData() const { return repeater_status_has_data_; }
  bool repeaterStatusStale() const { return repeater_status_stale_; }
  int32_t repeaterStatusScrollY() const { return repeater_status_scroll_y_; }
  const std::string& repeaterStatusMessage() const { return repeater_status_message_; }
  const std::vector<RepeaterNeighbour>& repeaterNeighbours() const { return repeater_neighbours_; }
  uint16_t repeaterNeighbourTotal() const { return repeater_neighbour_total_; }
  bool repeaterNeighboursStale() const { return repeater_neighbours_stale_; }
  const std::string& repeaterNeighboursMessage() const { return repeater_neighbours_message_; }
  int32_t repeaterNeighboursScrollY() const { return repeater_neighbours_scroll_y_; }
  std::string repeaterNeighbourLabel(size_t index) const;
  void setDisplaySleepTimeout(uint32_t seconds);
  uint32_t displaySleepTimeout() const { return display_sleep_timeout_seconds_; }
  bool takeDisplaySleepTimeoutChanged();
  RepeaterDiscoveryState repeaterDiscoveryState() const { return repeater_discovery_state_; }
  size_t repeaterDiscoveryCount() const { return repeater_discovery_results_.size(); }
  size_t repeaterDiscoverySelection() const { return repeater_discovery_selection_; }
  size_t repeaterDiscoveryOffset() const { return repeater_discovery_offset_; }
  const std::string& repeaterDiscoveryMessage() const { return repeater_discovery_message_; }
  std::string repeaterDiscoveryLabel(size_t index) const;
  ChannelManagementState channelManagementState() const { return channel_management_state_; }
  size_t channelManagementSelection() const { return channel_management_selection_; }
  const std::string& channelNameEntry() const { return channel_name_entry_; }
  const std::vector<Channel>& channelsForTest() const { return channels_; }
  uint8_t channelSlotCount() const { return channel_slot_count_; }
  const RadioSetupSettings& radioSetupLiveForTest() const { return radio_setup_live_; }
  const RadioSetupSettings& radioSetupPendingForTest() const { return radio_setup_pending_; }
  const std::vector<RadioScopeChoice>& radioScopeChoicesForTest() const { return radio_scope_choices_; }
  const std::vector<KnownFloodScope>& knownFloodScopesForTest() const { return known_flood_scopes_; }
  const std::string& activeFloodScopeNameForTest() const { return active_flood_scope_name_; }
  const std::string& scopeSettingsErrorForTest() const { return scope_settings_error_; }
  size_t radioScopeDiscoveredForTest() const { return radio_scope_discovered_count_; }
  bool radioScopeDiscoveryActiveForTest() const { return radio_setup_scan_active_; }
  size_t radioScopeResolvedForTest() const { return radio_scope_resolved_count_; }
  size_t radioScopeRequestsSentForTest() const { return radio_scope_requests_sent_; }
  size_t radioScopeValidRepliesForTest() const { return radio_scope_valid_replies_; }
  size_t radioScopeNoScopeRepliesForTest() const { return radio_scope_no_scope_replies_; }
  size_t radioScopeNoRepliesForTest() const { return radio_scope_no_reply_count_; }
  size_t radioScopeQueryErrorsForTest() const { return radio_scope_query_errors_; }
  size_t radioScopeInvalidRepliesForTest() const { return radio_scope_invalid_replies_; }
  size_t contactCountForTest() const { return contacts_.size(); }
  const std::string& radioScopeOutcomeForTest() const { return radio_scope_outcome_key_; }
  uint32_t radioScopePendingTagForTest() const { return radio_scope_pending_tag_; }
  size_t radioScopeSelectionForTest() const { return radio_scope_selection_; }
  size_t radioScopeSelectedScopeForTest() const { return radio_scope_selected_scope_; }
  size_t radioScopePageOffsetForTest() const { return radio_scope_page_offset_; }
  const std::string& radioSetupResultForTest() const { return radio_setup_result_; }
  const std::string& radioSetupDetailsForTest() const { return radio_setup_error_; }
  const std::string& radioSetupNameEntryForTest() const { return radio_setup_name_entry_; }
  size_t radioProfileSelectionForTest() const { return radio_profile_selection_; }
  size_t radioProfileOffsetForTest() const { return radio_profile_offset_; }
  size_t radioProfileCountForTest() const;
  size_t radioHashSelectionForTest() const { return radio_hash_selection_; }
  const std::string& radioScopeEntryForTest() const { return radio_scope_entry_; }
  void expireRadioScopeQueryForTest() {
    radio_scope_query_deadline_ = std::chrono::steady_clock::now();
    pollCompanion(0);
  }
  bool serviceRowVisibleForTest(size_t index) const {
    if (screen_ != UiScreen::Service || !content_) return false;
    const int row_y = 1 + static_cast<int>(index) * 26 -
        static_cast<int>(lv_obj_get_scroll_y(content_));
    return row_y >= 0 && row_y + 25 <= lv_obj_get_height(content_);
  }
  bool radioSetupActiveForTest() const { return radio_setup_active_; }
  const RadioSetupSettings& radioProfileDraftForTest() const { return radio_profile_editor_draft_; }
  size_t radioProfileFieldForTest() const { return radio_profile_editor_field_; }
  bool radioProfileEditingFieldForTest() const { return radio_profile_field_editing_; }
  const std::string& radioProfileErrorForTest() const { return radio_profile_error_; }

 private:
  struct DirectDiagnosticLocation {
    std::string conversation_key;
    size_t message_index = 0;
    std::string last_saved_state;
    uint64_t retry_operation_id = 0;
  };
  struct DirectRetryOperation {
    uint64_t id = 0;
    std::string conversation_key;
    size_t message_index = 0;
    std::vector<uint8_t> recipient_key;
    uint32_t timestamp = 0;
    std::string text;
    uint64_t logical_message_id = 0;
    uint8_t attempts_submitted = 0;
    uint8_t max_attempts = 8;
    uint64_t current_diagnostic_id = 0;
    std::string visible_state;
  };
  std::string tr(std::string_view key) const { return uiText(language_, key); }
  std::string trKnown(const std::string& text) const { return uiTranslateKnownEnglish(language_, text); }
  void render();
  void renderChannels();
  void renderChannelManagement();
  void renderContacts();
  void renderContactActions();
  void renderContactRoute();
  void renderRepeaterLogin();
  void renderRepeaterPassword();
  void renderLoginTimeoutActions();
  void renderResetPathConfirm();
  void renderRepeaterStatus();
  void renderRepeaterNeighbours();
  void renderGnssStatus();
  void renderSharePositionDestinations();
  void renderSharePositionConfirm();
  void renderSharePositionWaiting();
  void renderSharePositionResult();
  void renderAdvertLocationChoice();
  void renderAdvertLocationWaiting();
  void renderAdvertLocationFallback();
  void renderConversation();
  void renderMessageRouteList();
  void renderChannelSettings();
  void renderChannelRegionPicker();
  void renderMessageRoute();
  void renderService();
  void renderCompanionMenu();
  void renderGpsMenu();
  void renderAlertsSettings();
  void renderRadioSetupMenu();
  void renderRadioProfileOptions();
  void renderKeyboardSettings();
  void renderKeyboardShortcuts();
  void renderLanguageSettings();
  void renderThemeSettings();
  void renderAbout();
  void renderRadioSetup();
  void renderRadioProfileEditor();
  void renderRadioProfileConfirm();
  void renderRadioProfileResult();
  void renderTools();
  void renderRepeaterDiscovery();
  bool beginRadioSetup(bool fresh_wizard = false, bool network_only = false);
  bool beginRadioProfileEditor(bool standalone);
  void finishRadioProfileEditor();
  void cancelRadioProfileEditor();
  bool commitRadioProfileField();
  void applyStandaloneRadioProfile();
  void cancelRadioSetup(bool restore_early_profile);
  void beginRadioScopeScan();
  void finishRadioScopeScan();
  void sendNextRadioScopeQuery();
  void handleRadioScopeResponse(const Event& event);
  void openRadioScopeManager(bool standalone);
  bool refreshActiveFloodScope(std::string& error);
  std::string channelRegionIdentity(const Channel& channel) const;
  std::string selectedChannelRegion() const;
  std::string effectiveSelectedChannelRegion() const;
  bool channelRegionMissing() const;
  bool channelVisualAlertsOff(uint8_t channel_slot) const;
  bool setChannelVisualAlertsOff(uint8_t channel_slot, bool off);
  bool saveVisualAlertSettings(const VisualAlertSettings& settings);
  bool setOutgoingScopeForChannel(uint8_t channel_slot, std::string& error);
  void selectChannelRegion(size_t selection);
  bool activateKnownScope(const KnownFloodScope& scope);
  void removeSelectedKnownScope();
  void beginRemoveKnownScope();
  void confirmRemoveKnownScope();
  void persistKnownScopes();
  void applyRadioSetup();
  void enterRadioSetupReview();
  void startRepeaterDiscovery();
  void handleRepeaterDiscoveryEvent(const Event& event);
  void openSelectedChannel();
  void beginAddChannel();
  void beginRemoveChannel();
  void savePendingChannel(bool generated_key);
  void completeChannelRemoval();
  int findFreeChannelSlot() const;
  bool refreshChannelsFromCompanion(std::string& error);
  void handleChannelManagementKey(UiKey key);
  void openSelectedContact();
  void openSelectedContactActions();
  void querySavedAdvertPath();
  std::vector<std::string> contactActionLabels() const;
  void activateContactAction();
  void loadRepeaterLogin();
  void openLoginOptions(bool changing);
  void startRepeaterLogin(const std::string& password, RepeaterPasswordChoice choice,
                          bool remember, bool from_saved);
  void handleLoginEvent(const Event& event);
  void resetRepeaterPath(bool retry_after_reset);
  void requestRepeaterStatus();
  void handleRepeaterStatusEvent(const Event& event);
  void requestRepeaterNeighbours(uint16_t offset = 0);
  void handleRepeaterNeighboursEvent(const Event& event);
  void requestGnssStatus();
  void requestSetupGpsStatus();
  void toggleSetupGps();
  void handleGnssStatusEvent(const Event& event);
  void beginSharePosition();
  void chooseShareDestination();
  void confirmSharePosition();
  void requestShareGnssStatus();
  void handleShareGnssStatus(const GnssStatus& status);
  void startShareGpsOneShot();
  void cancelSharePosition(const char* result_key, bool return_to_tools = true);
  void sendSharePosition(const GnssStatus& status);
  bool freshShareFix(const GnssStatus& status) const;
  void beginAdvertLocationChoice(bool flood);
  void chooseAdvertLocationOption();
  void beginAdvertLocationWait();
  void requestAdvertGnssStatus();
  void handleAdvertGnssStatus(const GnssStatus& status);
  std::optional<std::pair<double, double>> cachedFreshGnssLocation() const;
  void startAdvertGpsOneShot();
  void showAdvertNoFix();
  void cancelAdvertLocation();
  void stopTemporaryAdvertGps();
  void sendAdvertWithLocation(const std::optional<std::pair<double, double>>& location);
  void saveLoginAfterSuccess();
  void sendDraft();
  void handleChannelTxResult(const Event& event);
  uint32_t nextChannelTxId();
  std::string outgoingChannelStatus(const UiMessage& message) const;
  enum class DirectStatusKind { Pending, Delivered, Failed };
  struct DirectStatus {
    DirectStatusKind kind;
    std::string text;
  };
  // Display text for an outgoing DM in the open conversation. This only reads
  // the stored delivery state; retry scheduling and ACK matching own it.
  DirectStatus outgoingDirectStatus(size_t index) const;
  void addDirectStatusLine(lv_obj_t* parent, int x, int y, int width, size_t index) const;
  bool showsDirectStatus(size_t index) const;
  size_t firstVisibleMessage(int content_height) const;
  void drainIncomingQueue(bool live_arrival = false);
  void appendIncoming(const IncomingMessage& message, bool live_arrival = false);
  void addIncomingNotification(const IncomingMessageTarget& target, bool eligible);
  void captureNotificationReturnState();
  void dismissIncomingNotification();
  void openIncomingNotificationMessage();
  void restoreNotificationReturnState();
  void renderIncomingNotification();
  void sortContactsByActivity(const std::string& preserve_public_key = {},
                              bool capture_current_selection = true);
  uint32_t contactActivityTimestamp(const Contact& contact) const;
  bool noteAdvertActivity(const std::vector<uint8_t>& public_key, uint32_t local_timestamp);
  void saveDraftFromWidget();
  void loadPersistentChannels(bool preserve_session = false);
  void persistChannel(uint8_t channel_index);
  void persistDirect(const std::string& public_key);
  size_t messageCount() const;
  const UiMessage& messageAt(size_t index) const;
  void invalidateMessagePage();
  bool ensureDirectHistory(const std::string& public_key);
  void refreshDirectDeliveryStates();
  void advanceDirectRetryOperations();
  void stopDirectRetryOperations(const std::string& final_state);
  uint64_t startDirectRetryOperation(const std::string& conversation_key,
                                     size_t message_index,
                                     const std::vector<uint8_t>& recipient_key,
                                     uint32_t timestamp, const std::string& text,
                                     const MessageDiagnostic& first_attempt);
  bool submitDirectRetryAttempt(DirectRetryOperation& operation, uint8_t attempt);
  void ingestChannelRxLogs();
  void applyObservedRoute(const ChannelRouteObservation& observation);
  bool updateStoredMessageRoute(uint8_t channel_slot, size_t message_index,
                                const StoredMessageRoute& route, bool outgoing);
  void rememberRouteAssociation(uint8_t channel_slot, size_t message_index,
                                uint32_t timestamp, const std::string& text,
                                const std::vector<uint8_t>& payload_identity);
  void rememberOutgoingRouteAssociation(uint8_t channel_slot, size_t message_index,
                                        uint32_t timestamp, const std::string& text);
  void preserveRouteListSelection(const std::vector<StoredMessageRoute>& routes);
  std::string messageRouteIdentity(const StoredMessageRoute& route) const;
  std::string routeHopLabel(const StoredMessageRoute& route, unsigned hop,
                            bool& known) const;
  void setFocus(bool composer);
  size_t visibleMessageRows() const;
  void updateCompositionCursor();
  void updateMessageByteIndicator();
  std::string currentDraftKey() const;
  void moveMessageSelection(int delta);
  void selectMessage(size_t index);
  void scrollMessageDetail(int direction, bool page = false);

  CompanionTools& companion_;
  KeyboardLayoutStore keyboard_layout_store_;
  LanguageStore language_store_;
  ThemeStore theme_store_;
  VisualAlertStore visual_alert_store_;
  ChannelHistoryStore history_store_;
  DirectMessageHistoryStore direct_history_store_;
  RepeaterLoginStore repeater_login_store_;
  ChannelRegionStore channel_region_store_;
  std::string app_version_ = appVersionFromReleaseManifest();
  std::vector<Channel> channels_;
  uint8_t channel_slot_count_ = 8;
  std::vector<Contact> contacts_;
  std::vector<RepeaterDiscoveryReply> repeater_discovery_results_;
  bool repeater_discovery_truncated_ = false;
  std::map<uint8_t, std::vector<UiMessage>> history_;
  std::map<uint8_t, size_t> unread_;
  std::map<std::string, std::vector<UiMessage>> direct_history_;
  std::map<uint8_t, ChannelHistoryIndex> channel_history_indexes_;
  std::deque<RxLogFrame> channel_rx_logs_;
  struct RecentChannelRouteAssociation {
    uint8_t channel_index = 0;
    uint32_t sender_timestamp = 0;
    std::string text;
    std::vector<uint8_t> payload_identity;
    size_t message_index = 0;
    std::chrono::steady_clock::time_point expires;
    bool outgoing = false;
  };
  std::deque<RecentChannelRouteAssociation> recent_channel_route_associations_;
  size_t received_rx_log_count_ = 0;
  std::optional<uint32_t> send_timestamp_override_for_test_;
  std::vector<KnownFloodScope> known_flood_scopes_;
  KnownFloodScopeStore known_scope_store_;
  std::map<std::string, std::string> channel_region_preferences_;
  VisualAlertSettings visual_alert_settings_;
  meshcore_linux::audio::IncomingChimeSettingsStore incoming_chime_settings_store_;
  meshcore_linux::audio::IncomingSoundMode incoming_sound_mode_ =
      meshcore_linux::audio::IncomingSoundMode::AllMessages;
  std::string visual_alert_error_;
  std::string channel_region_store_error_;
  std::string active_flood_scope_name_;
  std::string scope_settings_error_;
  std::string radio_scope_pending_remove_name_;
  std::string radio_scope_remove_candidate_name_;
  std::map<std::string, DirectMessageHistoryIndex> direct_history_indexes_;
  std::map<uint64_t, DirectDiagnosticLocation> direct_diagnostic_locations_;
  std::map<uint64_t, DirectRetryOperation> direct_retry_operations_;
  std::set<std::pair<std::string, size_t>> direct_submitting_rows_;
  uint64_t next_direct_retry_operation_id_ = 1;
  std::map<std::string, size_t> direct_unread_;
  std::map<std::string, std::string> session_drafts_;
  std::map<std::string, std::string> preserved_snapshot_drafts_;
  std::map<uint8_t, std::string> channel_config_keys_;
  std::map<uint8_t, std::string> loaded_history_keys_;
  std::map<uint32_t, std::pair<uint8_t, size_t>> pending_channel_tx_;
  uint32_t channel_tx_counter_ = 0;
  mutable std::vector<UiMessage> message_page_cache_;
  mutable std::vector<UiMessage> messages_test_cache_;
  mutable std::string message_page_key_;
  mutable size_t message_page_start_ = 0;
  mutable uint64_t message_page_loads_ = 0;
  uint64_t seen_event_overflow_count_ = 0;
  lv_display_t* display_ = nullptr;
  lv_obj_t* root_ = nullptr;
  lv_obj_t* content_ = nullptr;
  lv_obj_t* footer_ = nullptr;
  std::unique_ptr<CompactStatusHeader> status_header_;
  lv_obj_t* textarea_ = nullptr;
  lv_obj_t* focus_target_ = nullptr;
  lv_obj_t* detail_scroll_ = nullptr;
  lv_obj_t* detail_hint_ = nullptr;
  lv_obj_t* composition_cursor_ = nullptr;
  lv_obj_t* message_bytes_label_ = nullptr;
  lv_obj_t* editor_hint_label_ = nullptr;
  UiScreen screen_ = UiScreen::Channels;
  UiScreen return_screen_ = UiScreen::Channels;
  size_t selected_channel_ = 0;
  size_t channel_offset_ = 0;
  ChannelManagementState channel_management_state_ = ChannelManagementState::AddTypeChoice;
  size_t channel_management_selection_ = 0;
  uint8_t channel_remove_index_ = 0;
  std::string channel_name_entry_;
  std::string channel_pending_name_;
  std::vector<uint8_t> channel_pending_secret_;
  std::string channel_generated_secret_hex_;
  std::string channel_notice_key_;
  std::string channel_notice_detail_;
  std::string channel_secret_entry_;
  bool channel_add_is_hashtag_ = true;
  bool channel_notice_error_ = false;
  size_t selected_contact_ = 0;
  size_t contact_offset_ = 0;
  size_t contact_action_selection_ = 0;
  size_t contact_action_offset_ = 0;
  size_t tools_selection_ = 0;
  std::vector<SharePositionDestination> share_destinations_;
  size_t share_destination_selection_ = 0;
  size_t share_destination_offset_ = 0;
  SharePositionDestination share_destination_;
  size_t share_confirm_selection_ = 1; // Cancel is selected until explicitly moved to Send.
  std::string share_result_key_;
  std::string share_result_detail_;
  bool share_temporary_gps_ = false;
  bool share_gps_on_before_ = false;
  bool share_gps_preference_on_ = false;
  bool share_initial_status_seen_ = false;
  bool share_active_ = false;
  bool share_send_started_ = false;
  bool share_status_pending_ = false;
  bool share_command_pending_ = false;
  std::chrono::steady_clock::time_point share_deadline_{};
  std::chrono::steady_clock::time_point share_command_deadline_{};
  std::chrono::steady_clock::time_point share_next_poll_{};
  size_t advert_location_selection_ = 2; // Cancel is the safe default.
  size_t advert_fallback_selection_ = 1; // Cancel is the safe default.
  bool advert_flood_mode_ = false;
  bool advert_location_active_ = false;
  bool advert_send_started_ = false;
  bool advert_temporary_gps_ = false;
  bool advert_status_pending_ = false;
  bool advert_command_pending_ = false;
  bool advert_initial_status_seen_ = false;
  bool advert_gps_was_on_ = false;
  std::chrono::steady_clock::time_point advert_location_deadline_{};
  std::chrono::steady_clock::time_point advert_command_deadline_{};
  std::chrono::steady_clock::time_point advert_next_poll_{};
  std::optional<GnssStatus> gnss_status_;
  std::string gnss_status_error_;
  bool gnss_request_pending_ = false;
  bool setup_gps_status_pending_ = false;
  bool setup_gps_action_pending_ = false;
  bool setup_gps_enabled_ = false;
  bool setup_gps_busy_ = false;
  bool setup_gps_error_ = false;
  std::chrono::steady_clock::time_point setup_gps_deadline_{};
  std::chrono::steady_clock::time_point gnss_request_deadline_{};
  std::chrono::steady_clock::time_point gnss_next_refresh_{};
  std::chrono::steady_clock::time_point gnss_last_response_{};
  lv_obj_t* gnss_age_label_ = nullptr;
  std::string tools_result_key_;
  bool tools_result_error_ = false;
  size_t repeater_discovery_selection_ = 0;
  size_t repeater_discovery_offset_ = 0;
  uint32_t repeater_discovery_tag_ = 0;
  RepeaterDiscoveryState repeater_discovery_state_ = RepeaterDiscoveryState::Idle;
  std::string repeater_discovery_message_;
  std::chrono::steady_clock::time_point repeater_discovery_deadline_{};
  size_t route_offset_ = 0;
  size_t route_selected_hop_ = 0;
  AdvertPathLookup route_lookup_ = AdvertPathLookup::NotFound;
  SavedAdvertPath saved_advert_path_;
  std::string route_contact_key_;
  std::string route_contact_name_;
  std::string route_message_;
  size_t login_option_selection_ = 0;
  std::string login_custom_password_;
  enum class RepeaterLoginState { Options, Waiting, Success, UnexpectedResponse, Timeout, CommandError,
                                  ResetConfirm, ResetDone };
  enum class RepeaterStatusState { Idle, LoginRequired, Waiting, Ready, Timeout, CommandError, InvalidResponse };
  RepeaterStatusState repeater_status_state_ = RepeaterStatusState::Idle;
  RepeaterStatus repeater_status_data_;
  std::string repeater_status_message_;
  std::string repeater_status_contact_key_;
  std::vector<uint8_t> pending_status_public_key_;
  std::chrono::steady_clock::time_point repeater_status_deadline_{};
  uint64_t repeater_status_min_event_sequence_ = 0;
  uint32_t repeater_status_timeout_ms_ = 0;
  int32_t repeater_status_scroll_y_ = 0;
  bool repeater_status_has_data_ = false;
  bool repeater_status_stale_ = false;
  enum class RepeaterNeighboursState { Idle, LoginRequired, Waiting, Ready, Empty, Timeout, CommandError, InvalidResponse };
  RepeaterNeighboursState repeater_neighbours_state_ = RepeaterNeighboursState::Idle;
  std::vector<RepeaterNeighbour> repeater_neighbours_;
  uint16_t repeater_neighbour_total_ = 0;
  std::string repeater_neighbours_message_;
  std::string repeater_neighbours_contact_key_;
  uint16_t repeater_neighbours_pending_offset_ = 0;
  uint32_t repeater_neighbours_pending_tag_ = 0;
  uint32_t repeater_neighbours_timeout_ms_ = 0;
  uint64_t repeater_neighbours_min_event_sequence_ = 0;
  std::chrono::steady_clock::time_point repeater_neighbours_deadline_{};
  int32_t repeater_neighbours_scroll_y_ = 0;
  bool repeater_neighbours_has_data_ = false;
  bool repeater_neighbours_stale_ = false;
  bool repeater_neighbours_has_more_ = false;
  std::set<std::string> logged_in_repeater_keys_;
  RepeaterLoginState repeater_login_state_ = RepeaterLoginState::Options;
  RepeaterPasswordChoice login_choice_ = RepeaterPasswordChoice::Empty;
  SavedRepeaterLogin saved_repeater_login_;
  std::string login_password_;
  std::string login_status_;
  std::string login_role_;
  std::chrono::steady_clock::time_point login_deadline_{};
  bool saved_repeater_login_found_ = false;
  bool login_custom_remember_ = false;
  bool login_custom_remember_focus_ = false;
  bool login_changing_ = false;
  bool login_from_saved_ = false;
  bool login_outstanding_ = false;
  uint64_t login_min_event_sequence_ = 0;
  std::vector<uint8_t> ambiguous_login_public_key_;
  size_t timeout_retry_selection_ = 0;
  LoginRequestResult last_login_request_;
  std::vector<uint8_t> pending_login_public_key_;
  size_t message_offset_ = 0;
  size_t reading_message_offset_before_composer_ = 0;
  size_t message_selection_before_composer_ = 0;
  bool has_reading_offset_snapshot_ = false;
  size_t selected_message_ = 0;
  size_t message_route_selected_ = 0;
  std::string message_route_selected_identity_;
  int32_t message_route_list_scroll_position_ = 0;
  size_t channel_settings_selection_ = 0;
  size_t alerts_settings_selection_ = 0;
  size_t channel_region_selection_ = 0;
  std::string channel_region_error_key_;
  std::string channel_send_blocked_key_;
  size_t service_selection_ = 0;
  int32_t keyboard_shortcuts_scroll_y_ = 0;
  bool keyboard_shortcuts_rendered_ = false;
  size_t companion_menu_selection_ = 0;
  size_t gps_menu_selection_ = 0;
  size_t radio_setup_menu_selection_ = 0;
  size_t radio_setup_selection_ = 0;
  size_t radio_profile_selection_ = 0;
  size_t radio_profile_offset_ = 0;
  size_t radio_hash_selection_ = 0;
  size_t radio_profile_editor_field_ = 0;
  size_t radio_profile_option_selection_ = 0;
  size_t radio_profile_option_offset_ = 0;
  int radio_profile_error_field_ = -1;
  size_t radio_scope_selection_ = 0;
  size_t radio_scope_selected_scope_ = 0;
  size_t radio_scope_page_offset_ = 0;
  bool radio_scope_dispatch_pending_ = false;
  size_t radio_review_offset_ = 0;
  RadioSetupSettings radio_setup_live_;
  RadioSetupSettings radio_setup_pending_;
  RadioSetupSettings radio_setup_early_original_;
  RadioSetupSettings radio_profile_editor_draft_;
  std::vector<RadioScopeChoice> radio_scope_choices_;
  std::vector<RadioScopeTarget> radio_scope_targets_;
  std::vector<std::string> radio_scope_seen_prefixes_;
  std::vector<std::string> radio_scope_queried_public_keys_;
  size_t radio_scope_target_index_ = 0;
  size_t radio_scope_discovered_count_ = 0;
  size_t radio_scope_resolved_count_ = 0;
  size_t radio_scope_requests_sent_ = 0;
  size_t radio_scope_valid_replies_ = 0;
  size_t radio_scope_no_scope_replies_ = 0;
  size_t radio_scope_no_reply_count_ = 0;
  size_t radio_scope_query_errors_ = 0;
  size_t radio_scope_invalid_replies_ = 0;
  size_t radio_scope_added_count_ = 0;
  uint32_t radio_scope_pending_tag_ = 0;
  std::vector<uint8_t> radio_scope_pending_key_;
  std::string radio_scope_pending_name_;
  std::string radio_scope_outcome_key_;
  std::string radio_scope_query_error_;
  bool radio_setup_active_ = false;
  bool radio_profile_editor_standalone_ = false;
  bool radio_profile_field_editing_ = false;
  bool radio_profile_result_return_confirm_ = false;
  bool radio_setup_fresh_wizard_ = false;
  bool radio_setup_network_only_ = false;
  bool radio_scope_standalone_ = false;
  bool radio_setup_early_profile_applied_ = false;
  bool radio_setup_scan_active_ = false;
  bool radio_setup_queries_pending_ = false;
  size_t radio_scope_queries_outstanding_ = 0;
  std::chrono::steady_clock::time_point radio_scope_query_deadline_{};
  std::string radio_setup_name_entry_;
  std::string radio_scope_entry_;
  std::string radio_setup_error_;
  std::string radio_setup_result_;
  std::string radio_profile_entry_;
  std::string radio_profile_error_;
  std::string radio_profile_result_;
  std::string radio_setup_marker_path_;
  std::string radio_setup_pending_marker_path_;
  size_t keyboard_layout_selection_ = 0;
  KeyboardLayout keyboard_layout_ = KeyboardLayout::US;
  std::string keyboard_layout_status_;
  size_t language_selection_ = 0;
  UiLanguage language_ = kEnglishLanguage;
  std::string language_status_;
  size_t theme_selection_ = 0;
  UiTheme theme_ = UiTheme::Default;
  std::string theme_status_;
  bool composer_focused_ = false;
  bool message_detail_open_ = false;
  int32_t message_route_scroll_position_ = 0;
  bool editor_return_to_detail_ = false;
  bool direct_conversation_ = false;
  bool detail_hint_visible_ = false;
  bool queue_drain_active_ = false;
  bool service_overlay_ = false;
  bool render_pending_ = false;
  bool service_controls_busy_ = false;
  uint64_t render_generation_ = 0;
  int32_t detail_scroll_position_ = 0;
  int composer_y_ = 117;
  int composer_height_ = 26;
  std::chrono::steady_clock::time_point detail_hint_deadline_{};
  std::string draft_;
  // Channel reply drafts are scoped by their exact sender name. The empty
  // value selects the ordinary channel draft; DMs continue to use the peer key.
  std::string active_reply_sender_;
  std::string direct_contact_key_;
  std::vector<uint8_t> companion_public_key_;
  std::string local_node_name_;
  mutable std::string status_ = "TCP companion";
  bool companion_ready_ = false;
  std::function<bool(const char*, bool)> incoming_message_activity_;
  struct NotificationReturnState {
    UiScreen screen = UiScreen::Channels;
    size_t selected_channel = 0;
    size_t channel_offset = 0;
    size_t selected_contact = 0;
    size_t contact_offset = 0;
    size_t selected_message = 0;
    size_t message_offset = 0;
    bool direct_conversation = false;
    std::string direct_contact_key;
    bool message_detail_open = false;
    int32_t detail_scroll_position = 0;
    int32_t message_route_scroll_position = 0;
    bool composer_focused = false;
    bool had_textarea = false;
    bool editor_return_to_detail = false;
    bool detail_hint_visible = false;
    std::string draft;
    std::string active_reply_sender;
    size_t composer_cursor = 0;
    bool has_reading_offset_snapshot = false;
    size_t reading_message_offset_before_composer = 0;
    size_t message_selection_before_composer = 0;
  };
  std::optional<IncomingMessageTarget> incoming_notification_;
  std::optional<NotificationReturnState> notification_return_state_;
  std::chrono::steady_clock::time_point incoming_notification_deadline_{};
  size_t incoming_notification_burst_count_ = 0;
  lv_obj_t* incoming_notification_overlay_ = nullptr;
  std::string incoming_notification_title_for_test_;
  std::string incoming_notification_preview_for_test_;
  uint32_t display_sleep_timeout_seconds_ = DisplaySleepControl::kDefaultTimeoutSeconds;
  bool display_sleep_timeout_changed_ = false;
  std::string service_state_text_ = "Checking service";
  bool service_running_ = false;
  bool service_autostart_ = false;
  bool service_busy_ = false;
  ServiceAction service_action_ = ServiceAction::None;
};

// Converts real Linux evdev records to the Cardputer's navigation/text model.
// On Cardputer Zero, F/X/Z/C are directional in reading screens and ordinary
// text while composing. Linux arrow keycodes (including kernel-translated Fn
// chords) are accepted as navigation keys.
class EvdevKeyboard {
 public:
  bool openDevice(const std::string& path, std::string& error);
  void close();
  void poll(CompanionUi& ui, DisplaySleepControl* display_sleep = nullptr);
  bool dispatchKeyEvent(int code, int value, bool shift, bool compose, CompanionUi& ui,
                       bool fn = false, DisplaySleepControl* display_sleep = nullptr,
                       bool cardputer_zero_keyboard = false);
  static bool keyEvent(int code, int value, bool shift, bool compose, CompanionUi& ui,
                       bool fn = false, bool alt = false,
                       KeyboardLayout layout = KeyboardLayout::US,
                       bool cardputer_zero_keyboard = false);
 private:
  int fd_ = -1;
  bool shift_ = false;
  bool caps_lock_ = false;
  bool enter_down_ = false;
  bool wake_gesture_suppressing_ = false;
  bool left_alt_ = false;
  bool cardputer_zero_keyboard_ = false;
  std::vector<int> held_keys_;
  std::vector<int> notification_suppressed_keys_;
};

// Headless simulator display used by automated interaction tests and screenshots.
bool createSimulatorDisplay();
bool saveSimulatorScreenshot(const std::string& path);
void destroySimulatorDisplay();

} // namespace meshcore_linux
