# MeshCore 1.19.0 · GUI 0.3.4

- Added **K/L/M/N** navigation in channel message history: K selects the first
  message, L pages up, M pages down, and N selects the last message. The
  selection remains visible and Enter opens the selected message.
- Added **Setup → Keyboard shortcuts**, a scrollable reference to the
  context-sensitive bindings, including screen-specific actions and keys that
  type normally in the composer.
- Added **Setup → Alerts** with independent **Popups** and **Wake screen**
  settings. A channel can disable both visual alerts without changing sound,
  history, or unread handling.
- Added **Setup → Alerts → Sound** with **All messages**, **Direct messages
  only**, and **Off**. All messages preserves the previous chime behavior.
  Direct messages only keeps sound for DMs and silences all channel messages,
  including private channels. The shared preference applies to subsequent
  messages while the GUI is closed; Companion does not need a restart.
- Added the Polish **Tylko DM** label.

Companion remains at upstream `1.19.0`.

## Earlier package note

The `1.19.0.gui0.3.2.1` package was a smaller reissue of GUI 0.3.2. It had the
same GUI features and behavior as `1.19.0.gui0.3.2`; only the package size was
reduced.
