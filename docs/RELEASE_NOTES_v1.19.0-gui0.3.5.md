# MeshCore 1.19.0 · GUI 0.3.5

Companion remains at upstream version 1.19.0. This release adds richer route
and delivery information to the Cardputer Zero GUI.

## What's new

- **Incoming route list:** Press **V** on a received channel message to review
  each distinct recorded route. Routes are ordered by most recent reception
  and show the last relay, hop count, known relay count, and receiver-side SNR.
  Enter opens the selected route's full ordered path. Repeated receptions of
  the same route update its SNR and recency; alternative paths remain separate.
- **Outgoing channel status:** The conversation row updates after Companion
  confirms local radio TX completion and as this Cardputer hears relayed copies.
  The heard-relay count is based on distinct last-hop relay IDs. Press **V** to
  inspect those relay paths. A heard relay is not confirmation that the
  recipient received the message.
- **Direct-message delivery status and retries:** Outgoing DMs show **Sending**,
  **Sending (attempt N/M)**, **Delivered**, or **Failed**. The GUI retries up to
  eight attempts total, including the first, for shorter messages; longer
  UTF-8 messages use the supported four-attempt limit. A matching recipient
  acknowledgement marks the original row Delivered and stops future retries,
  including when the acknowledgement arrives late. One user send remains one
  history entry.

## Compatibility

The Full ARM64 package keeps the existing `meshcore-companion` package ID,
AppLaunch application identity, Companion service configuration, and upstream
Companion 1.19.0. It upgrades the 1.19.0.gui0.3.4 package. The package's
manifest records the source commit used to build it.
