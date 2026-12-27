# App Store listing reference and GUI 0.3.5 update

**Title:** MeshCore Companion

**One-line summary:** MeshCore messaging with a background Bluetooth LE Companion that starts at boot

**Categories:** Hardware & IoT; Radio & Comms

**License:** MIT

**Permanent share code:** `MCZP`

**Source repository:** https://github.com/narcolo/meshcore-cardputer-zero

## Published update for GUI 0.3.5

**Package version:** `1.19.0.gui0.3.5`; upstream Companion `1.19.0`.
**Package SHA-256:** `3ed67332ee7a28d44b1e5e06b54ac76e2ee098440f2fce92d68cd893d82bb857`.

### What's new in GUI 0.3.5

View multiple recorded routes for one received channel message. Press V to compare last relays, hop counts, and receiver SNR, then open a route to inspect its ordered path. Outgoing channel messages show local radio transmission status and the number of distinct relays heard back; heard relays are not delivery confirmation. Outgoing direct messages show delivery state and retry automatically while awaiting a matching recipient acknowledgement. A late matching acknowledgement can still update the original message.

**Published version:** `1.19.0.gui0.3.5`; GUI `0.3.5`; upstream Companion `1.19.0`.

**Publication status:** The Store registry lists `MCZP` as approved at version
`1.19.0.gui0.3.5`. Its package SHA-256 matches the published GitHub release.

- [Cardputer Zero Store listing](https://cardputer.cc/#/apps/MCZP)
- [GitHub release v1.19.0-gui0.3.5](https://github.com/narcolo/meshcore-cardputer-zero/releases/tag/v1.19.0-gui0.3.5)

## Published full description

MeshCore Companion runs in the background and starts at boot by default.
Connect from the official MeshCore mobile app over Bluetooth Low Energy (BLE),
even while the on-device GUI is closed. Open MeshCore from AppLaunch to use the
keyboard-driven GUI directly.

A fresh install starts Companion immediately and enables it at boot. Upgrades
preserve the existing service and autostart settings.

The Radio setup wizard guides you through the node name, radio profile, path
hash length, and region settings. You can also edit these settings separately.

Open Setup → Radio setup → Region Scope to discover regions from nearby
repeaters or add them by name. Discovered regions are saved automatically. You
can remove saved regions and set or clear the default region for outgoing
messages. Clearing the default keeps the saved regions available for
identifying incoming messages.

Press S inside a channel to open Channel settings. Choose a saved region for
that channel’s outgoing messages, or select Default to follow Companion’s
current setting.

Open a received channel message to see its timestamp and, when available, its
hop count, path hash width, and detected region. Press V from the message list
or an opened message to inspect the recorded route when route data is available.

Check GNSS status, share your position with a channel or contact, or include
coordinates in a Flood or Zero-hop Advert after confirming.

Requires an M5 Cardputer Zero, a CAP LoRa-1262, and a suitable antenna.

### What's new in GUI 0.3.4

Navigate message history with K/L/M/N and find the full keyboard reference in
Setup. Control popups and screen wake separately, and turn off visual alerts
for individual channels. Set notification sound to All messages, Direct
messages only, or Off. Direct messages only keeps sound for DMs and silences
all channel messages, including private channels. The sound setting also
applies while the GUI is closed.

## Polish description draft

The published registry currently has no Polish locale entry. Keep this text as
an unpublished translation draft, not as the live Store description.

Cardputer Zero działa jako samodzielny Companion Bluetooth LE dla oficjalnej
aplikacji mobilnej MeshCore. Możesz wysyłać i odbierać wiadomości LoRa z
telefonu, nawet gdy lokalne GUI jest zamknięte. Otwórz MeshCore z AppLaunch,
aby używać lokalnego interfejsu klawiaturowego. Nowa instalacja uruchamia
Companion od razu i włącza go przy starcie systemu; aktualizacja zachowuje
bieżący stan usługi i autostartu.

GUI 0.3.4 dodaje nawigację po historii wiadomości klawiszami K/L/M/N oraz
pełną ściągę skrótów w Ustawienia → Skróty klawiaturowe. W Ustawienia → Alerty
można niezależnie włączać okna i wybudzanie ekranu, a dla kanału wyłączyć oba
alerty wizualne. W Ustawienia → Alerty → Dźwięk są tryby Wszystkie wiadomości,
Tylko DM i Wył. Tylko DM odtwarza dźwięk dla DM-ów; wycisza wszystkie
wiadomości kanałowe, również w kanałach prywatnych. Ustawienie dźwięku działa
także po zamknięciu GUI.

## Screenshots

The Store listing uses native 320×170 screenshots with fictional data. Keep
the existing approved captures unless the Store listing is refreshed separately.
