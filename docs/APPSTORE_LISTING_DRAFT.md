# App Store listing draft — v1.19.0-gui0.3.4

**Title:** MeshCore for M5 CardputerZero

**One-line summary:** Standalone Bluetooth LE companion for MeshCore LoRa messaging on Cardputer Zero.

**Categories:** Radio & Comms; Hardware & IoT

**License:** MIT

**Permanent share code:** `MCZP`

**Source repository:** https://github.com/narcolo/meshcore-cardputer-zero

**Candidate versions:** Debian/AppBuilder `1.19.0.gui0.3.4`; About
`v1.19.0-gui0.3.4`; GUI `0.3.4`; upstream Companion `1.19.0`.

**Review status:** App Store update candidate for the existing `meshcore-companion` listing. The exact package must pass the Developer Center checker before submission. The current listing form has no dedicated
release-notes field, so the “What's new” section is part of the full
description. Keep the GitHub link in Source repository; do not add a duplicate
README link to the description.

## Full description

Use your Cardputer Zero as a standalone Bluetooth LE companion for the official
MeshCore mobile app. Send and receive LoRa messages from your phone even if you
never open the local AppLaunch interface. MeshCore Companion runs in the
background, including when its GUI is closed. With Autostart enabled,
Companion starts at boot; this does not launch the GUI.

This independent Linux port based on upstream MeshCore Companion installs the
Companion system service and an optional keyboard-driven LVGL app in AppLaunch.
The service runs as the selected non-root account. Open MeshCore in AppLaunch
to read or send messages or manage Companion. Setup → Companion provides
Start now/Stop now and Start on boot controls.

Setup → Radio setup offers a first-time Wizard and separate Radio profile,
Path hash length, and Region Scope screens. The wizard lets you review settings
before applying them. Region Scope lets you discover, add, remove, and choose
the outgoing Flood scope. Manual radio setup changes frequency, bandwidth,
spreading factor (SF), or coding rate (CR) while preserving the other values.

Tools → GPS contains GNSS Status and Share my position. Flood Advert and
Zero-hop Advert can include one current GPS fix after explicit confirmation.
Coordinates are not added to ordinary messages or Adverts automatically.

### What's new in GUI 0.3.4

- **Setup → Alerts → Sound** now offers All messages, Direct messages only, and Off.
- Direct messages only plays for DMs, including messages sent through private channels. Off silences incoming-message chimes.
- The preference is shared with the Linux Companion and applies while the GUI is closed, without restarting Companion.

Earlier GUI updates added per-channel outgoing Region selection, View route, saved Region Scope management, built-in Sym punctuation input, and full-screen incoming-message notifications.

**Hardware required:** M5 CardputerZero running Linux/ARM64, CAP LoRa-1262,
and a suitable LoRa antenna. Radio settings must match the intended mesh
network and comply with local regulations.

For first-time setup, use Setup → Radio setup → Wizard, or connect over BLE
with the official MeshCore mobile app and configure the local network's radio
settings there. The GUI does not automatically share coordinates.

MeshCore for M5 CardputerZero is licensed under the MIT License. Bundled
third-party components retain their respective licenses; see `license.txt`
and the third-party notices. For bugs, questions, or suggestions, open an issue
in the Source repository. Include the version shown in Setup → About and steps
to reproduce a bug.

## Polish summary

Samodzielny Companion Bluetooth LE i radio LoRa MeshCore dla Cardputer Zero.

## Polish description draft

Cardputer Zero działa jako samodzielny Companion Bluetooth LE dla oficjalnej
aplikacji mobilnej MeshCore. Wysyłaj i odbieraj wiadomości LoRa z telefonu
nawet bez otwierania lokalnego interfejsu AppLaunch. Usługa MeshCore Companion
działa w tle także po zamknięciu GUI. Przy włączonym Autostarcie Companion
uruchamia się po starcie systemu; GUI nie uruchamia się automatycznie.

GUI 0.3.4 dodaje w Ustawienia → Alerty → Dźwięk tryby Wszystkie wiadomości, Tylko DM i Wył. Tryb Tylko DM odtwarza dźwięk dla wiadomości prywatnych, także w prywatnych kanałach. Wył. wycisza dźwięk nowych wiadomości. Ustawienie działa również po zamknięciu GUI i nie wymaga restartu Companion. Wcześniejsze wersje GUI dodały wybór regionu dla kanału, View route, zarządzanie Region Scope, interpunkcję Sym i pełnoekranowe powiadomienia. Wymagany sprzęt: M5 CardputerZero, CAP LoRa-1262 i antena LoRa.

## Screenshots

Proposed captures are native 320×170 simulator images with fictional data:

1. `docs/screenshots/release/channels-320x170.png`
2. `docs/screenshots/release/conversation-320x170.png`
3. `docs/screenshots/release/setup-320x170.png`

Retain these captures if review confirms they still represent the current
screens; no screenshots were regenerated in this pass.
