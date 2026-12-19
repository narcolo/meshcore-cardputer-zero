# MeshCore for M5 CardputerZero — MeshCore 1.19.0 · GUI 0.3.2

- Proposed Git tag: `v1.19.0-gui0.3.2`
- Proposed Debian and AppBuilder version: `1.19.0.gui0.3.2`
- Upstream MeshCore Companion: `1.19.0`
- GUI: `0.3.2`

## What's new in GUI 0.3.2

- Added a per-channel Region setting. Choose **Default** to follow Companion's
  current outgoing Flood region, or choose a saved region for messages and
  replies sent in that channel.
- The channel's selected region is stored by its stable identity, so reusing a
  channel slot does not inherit another channel's choice.
- Includes **View route** from the channel message list and opened-message
  screen, with recorded route details and known repeater names.

The per-channel GUI send flow was verified on Cardputer Zero with BLE
disconnected. Concurrent BLE scope changes were not part of that check. This
GUI-only candidate does not include the separate Linux Companion bridge work;
do not treat simultaneous GUI/BLE scoped sends as verified.

This is a local review candidate. No package has been built from a clean
release commit, and this candidate has not been published.
