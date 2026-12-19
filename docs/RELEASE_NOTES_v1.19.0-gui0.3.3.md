# MeshCore 1.19.0 · GUI 0.3.3

- Added full-screen notifications for live incoming channel messages and DMs.
  Notifications wake the display, preserve the current view and draft, and open
  the exact message shown when Enter is pressed. Esc closes the notification;
  otherwise it disappears after 10 seconds.
- Consecutive arrivals keep the first message preview and target and show `+N`
  for additional messages. Startup and reconnect backfill do not wake the display
  or show a popup.
- Fixed notification suppression when a live message arrives while the display
  is asleep with that channel open at its newest message. The screen wakes and
  the notification appears; an already-awake view at the newest message still
  suppresses it.
- Added matching Polish and Cyrillic glyphs for 22 px notification text. The
  notification uses the existing 14×14 emoji artwork.

Companion remains at upstream 1.19.0.
