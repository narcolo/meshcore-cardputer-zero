# MeshCore for M5 CardputerZero — MeshCore 1.19.0 · GUI 0.3.0

- Git tag: `v1.19.0-gui0.3.0`
- Debian and AppBuilder version: `1.19.0.gui0.3.0`
- Upstream MeshCore Companion: `1.19.0`
- GUI: `0.3.0`

## What's new in GUI 0.3.0

- Added **Setup → Radio setup → Region Scope** for managing saved regions.
  Discover scopes from repeaters, add or remove a region, and set or clear the
  outgoing default independently of the radio profile and path-hash length.
- Opened channel messages can show their recorded route metadata: hop count,
  path-hash width, and a uniquely matched Flood scope. Unknown or ambiguous
  scopes are left blank. Metadata is saved with the message and remains after
  restarting the GUI.
- Fixed the built-in Cardputer Zero blue **Sym** punctuation layer in message
  drafts and manual Region Scope entry. Punctuation such as `-`, `+`, and `?`
  now works without changing external keyboard behavior.

Companion remains on upstream version `1.19.0`. This is a local review
candidate; the package has not been committed, validated by Developer Center,
or published.
