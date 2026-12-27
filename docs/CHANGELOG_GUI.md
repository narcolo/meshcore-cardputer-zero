## 0.3.5 — `v1.19.0-gui0.3.5` release

- Incoming channel messages can retain multiple distinct received routes. **V**
  opens the route list, sorted by most recent reception; each entry shows the
  last relay, hop count, known relay count, and receiver SNR. Enter opens that
  route's ordered hop path. Repeated receptions update the matching path
  instead of adding another message or route row.
- Outgoing channel messages show local radio TX status and the number of
  distinct last-hop relays heard by this device. **V** opens the relay list and
  its recorded paths. Heard relays are reception information, not delivery
  confirmation.
- Outgoing direct messages show **Sending**, **Sending (attempt N/M)**,
  **Delivered**, or **Failed** (localized in Polish). The GUI retries while it
  awaits a matching recipient acknowledgement, keeps one history row per send,
  and accepts a matching late acknowledgement after the final attempt.
- Direct-message retry limits count the initial attempt: up to eight attempts
  for shorter messages, or four for messages above the existing UTF-8 encoded
  length boundary. The receiver's duplicate handling keeps retries from
  creating duplicate visible messages.

# CardputerZero GUI changelog

## 0.3.4 — Cardputer Zero App Store update

- Added **K/L/M/N** navigation in channel message history: first message, page
  up, page down, and last message. The selected row stays visible and Enter
  opens it as usual.
- Added **Setup → Keyboard shortcuts**, a scrollable reference for the
  context-sensitive bindings, including keys that remain text in the composer.
- Added **Setup → Alerts** with independent **Popups** and **Wake screen**
  controls. Channel settings can turn both visual alerts off for one channel.
- Added **Setup → Alerts → Sound** with **All messages**, **Direct messages
  only**, and **Off**. All messages preserves the previous chime behavior.
  Direct messages only keeps sound for DMs and silences all channel messages,
  including private channels. The shared preference applies while the GUI is
  closed and does not require a Companion restart.
- Added the Polish **Tylko DM** label.

## 0.3.3 — `v1.19.0-gui0.3.3` release candidate

- Added full-screen incoming-message notifications for live channel messages and
  DMs. A notification wakes the display, opens the exact stored message with
  Enter, closes with Esc, and expires after 10 seconds without changing unread
  state.
- Consecutive arrivals keep the first notification target and preview, with a
  `+N` count for additional messages. Startup and reconnect backfill remain quiet.
- New channel messages and DMs can show a full-screen notification. If the display is asleep, a new message wakes it and shows the notification even when that channel is already open. An already-awake view at the newest message still suppresses the popup.
- Added matching Polish and Cyrillic glyphs for 22 px notification text. The
  notification uses the existing 14×14 emoji artwork.

## 0.3.2 — `v1.19.0-gui0.3.2` local review candidate

- Added **View route** from the channel message list and opened-message view,
  showing saved route metadata and known repeater names.
- Added a per-channel outgoing Region selection in Channel settings. A channel
  can use the live global default or an explicit saved region; replies use the
  same send path. The selection is saved by channel identity.
- The candidate was tested on Cardputer Zero with the phone disconnected from
  BLE. Concurrent BLE scope changes were not tested; this GUI-only candidate
  does not include the separate Linux Companion bridge work.

## 0.3.2.1 — smaller package reissue

- Reissued the 0.3.2 Full package with a smaller download size. The GUI feature
  set and behavior are the same as 0.3.2; this was a packaging change only.

## 0.3.1 — `v1.19.0-gui0.3.1` local review candidate

- Added **View route** from the channel message list and opened-message view,
  showing saved route metadata and known repeater names without saving raw RF
  packet bytes.

## 0.3.0 — `v1.19.0-gui0.3.0` review candidate

- Added **Setup → Radio setup → Region Scope** to manage saved regions. Discover
  scopes from repeaters, add or remove a region, and set or clear the outgoing
  default independently of the radio profile and path-hash length.
- Opened channel messages can show recorded route details: hops, path-hash
  width, and a uniquely matched Flood scope. Unknown or ambiguous scopes remain
  blank; route metadata is saved with the message and survives GUI restarts.
- Fixed the built-in Cardputer Zero blue **Sym** punctuation layer in message
  composition and manual Region Scope entry, including `-`, `+`, and `?`.

This candidate keeps Companion at `1.19.0`. Exact-package validation and release
approval are pending.

## 0.2.1 — `v1.19.0-gui0.2.1` review candidate

- Corrected **Share my position** destination labels: the built-in Public
  channel displays as `Public`, hashtag channels retain their stored `#`, and
  ordinary/private channel names are not given a hashtag prefix. This applies
  to the destination, confirmation, waiting, and result screens.
- Fixed an issue that prevented some repeaters from displaying their full
  Neighbours lists. The decoder reads the declared number of 11-byte records
  and accepts the expected AES zero padding while still rejecting malformed
  lengths and nonzero padding. The nine-entry case is tested and was verified
  on Cardputer Zero.
- Fixed outdated Repeater Status information when login is required. Status
  and Neighbours now ask for login before sending requests, clear old Status
  values, and ignore late replies for a different repeater.
- Introduced independent GUI and Companion version numbering. About shows
  Companion `1.19.0` and GUI `0.2.1` separately.

This GUI version is paired with Companion 1.19.0. The package and Store
validation for this review candidate are pending.

## 0.2.0 — `v1.19.0-cardputer-zero.7` review candidate

Since GUI 0.1.0 / the published `.6` release:

- Added **Setup → Radio setup** with a guided first-time wizard, manual editing
  of frequency, bandwidth, SF, and CR, and a separate path-hash/Flood-scope
  screen. Wizard changes are reviewed before applying.
- Added Flood-scope discovery from repeaters, with manual entry and no-scope
  choices when discovery does not return a usable list.
- Grouped **Share my position** and **GNSS Status** under **Tools → GPS**.
- Added one-time GPS coordinates to Flood and Zero-hop Adverts after explicit
  confirmation; the stored Advert location policy remains unchanged.
- Split Companion service controls into **Setup → Companion** and clarified
  the separate Start now/Stop now and Start on boot actions.
- About now displays the upstream Companion version, CardputerZero release,
  and independent GUI version.

This changelog describes GUI changes. The App Store package at GUI `0.3.5` pairs with Companion `1.19.0`.
