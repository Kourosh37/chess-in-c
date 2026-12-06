# TODO

## Local-network multiplayer for Chess37

**Status** · Implemented locally. Keep this TODO until the installed Windows and Android builds, QR camera input on a phone, and the physical cross-device matrix pass.

Local verification covered Qt 6.8.3 and 6.10.2, two independent Linux processes, the 320 px Qt Quick interface, multicast discovery, QR decode from an injected video frame, disconnect after commit, restart, draw and rematch. The Linux DEB and extracted portable archive passed the TLS probe. The extracted archive also passed graphical startup under Xvfb without SDK paths. The physical-device checks remain open.

Two players on reachable Wi-Fi, Ethernet or a hotspot can play a friendly game using their own devices. The first release targets Linux, Windows and Android. The shared protocol and direct-connect flow also cover future macOS and iOS builds. Initial scope is one host, one guest and standard chess without accounts, ratings or a relay server.

### Product decisions

See the [LAN UI and UX plan](docs/lan-ux.md) for screen flows and design acceptance criteria. The current [wire protocol and local checks](docs/lan-protocol.md) describe the implementation.

- Use the **Play a Friend** pattern from Chess.com. Keep time and color selection in the invitation and show the proposed rules before both players are ready. [Chess.com friend challenges](https://support.chess.com/en/articles/8588467-how-do-i-play-a-friend)
- Use the room pattern from Mario Kart. A host creates the room and a guest selects it. Chess37 adds a permanent direct-address route and a clear way to resume the same match after a disconnect. [Nintendo local multiplayer guide](https://en-americas-support.nintendo.com/app/answers/detail/a_id/29175/)
- Label the home entry **Play on local network**. Keep **Two players on this device** as the separate existing mode. Use the existing board, move history, piece sets, clock picker and app theme. Keep each player's own side at the bottom.
- Give connection status a small, persistent place above the board. Show useful actions for permission denial, incompatible versions, a closed room, or a failed connection. Keep the confirmed board visible during recovery. Use an inline status or bottom sheet at phone widths, with no full-page scrolling during play. Pair status colors with text, keep keyboard focus predictable, and respect reduced motion.
- Use the host and guest roles for the entire match. A restart can restore the host on the original device. Host migration, spectator seats, and internet matchmaking are outside this release.

### 0. Verify the cross-platform foundation

- [ ] Build a two-process probe with the Qt 6.8 minimum used by Chess37. Verify asynchronous direct connections, IPv4, scoped IPv6, a port allocated by the OS, and a TLS handshake on Linux, Windows and Android. Include host and guest on each platform.
- [ ] Verify Qt's TLS backend and local-identity provisioning in the actual DEB/RPM, Windows installer and signed Android APK. Use Qt Network for transport and a platform service or maintained crypto library for certificate and key generation. Test that a host identity survives app restart and that a missing backend produces a clear error. Document the chosen backend, runtime dependencies and versions in the repository. [Qt 6.8 QSslServer](https://doc.qt.io/qt-6.8/qsslserver.html) · [TLS 1.3](https://www.rfc-editor.org/rfc/rfc8446.html)
- [ ] Add a host/guest integration test on loopback using an isolated data directory. Establish the baseline with the existing engine, storage and QML tests before changing game flows.

**Exit criterion** · Every target can both accept and initiate an encrypted connection from its packaged build. Record scoped IPv6 and platform-specific results before exposing the UI.

### 1. Define the protocol and direct connection

- [x] Keep the session in C++ alongside `GameController`. Give the session ownership of the socket, authentication and reconnect lifecycle. Reuse legal-move generation and the existing rules, time-control and record helpers. Expose read-only connection state and explicit actions to QML. Use a single host command queue to serialize moves, results, timeout and disconnect events.
- [x] Use TCP with `QSslServer` and `QSslSocket` and preserve the same transport for both manual and discovered joins. Set transport policy in the probe, targeting TLS 1.3 with no plaintext fallback. Pin the host certificate identity to the invitation. A manual or discovered first join can compare or copy the fingerprint out of band. QR carries the full pin. Reconnect uses the pin already verified for that match. Reject all handshake or certificate errors except the trust and naming differences explicitly accounted for by a verified local pin.
- [x] Use a four-byte big-endian length and a compact UTF-8 JSON object per message. Start with a 1 MiB frame limit, bound the outbound queue and require explicit type and version fields. Negotiate the protocol major/minor in the handshake and validate required fields, types and bounds before dispatch. Include a stable error code and log sanitised local diagnostics. Cover fragmented, combined, oversized and stalled input.
- [ ] Define message groups before wiring the UI. Pairing uses `Hello`, `Join`, `JoinRequest` and `JoinResult`. Game setup and recovery use `Snapshot`, `Ready`, `Countdown` and `Running`. Live play uses `Action`, `ActionResult`, `StateUpdate`, `Ping` and `Pong`. Use a separate `Resume` request with seat proof. Add JSON examples and invalid-message fixtures beside the protocol tests.
- [x] Use a random match UUID, a per-seat 256-bit reconnect credential, and one optional single-use invitation per new guest. Require host approval, expire invitations after a starting default of five minutes, and limit pending handshakes and repeated requests. Authenticate the seat from the connection, clear obsolete sockets on resume, and omit secrets from DNS-SD, logs, the Library and PGN. Verify a changed host pin before any credential can be sent.
- [ ] Parse explicit IPv4 and IPv6 endpoints including bracketed IPv6 with a port. Use the guest's own interface scope for link-local IPv6. Present eligible host addresses without assuming the interface name. Keep the listener active only for a created or restored room. Surface socket errors separately from discovery results.

**Exit criterion** · Two devices join through an entered address with the internet disconnected, a second guest cannot take an occupied seat, and an incompatible protocol or host identity gives a specific error.

### 2. Integrate the room, match and authoritative state

- [x] Build **Create room** and **Join game** in the existing home/navigation flow. The host chooses White, Black or Random and one of the existing time presets before inviting. Show the guest the same rules in the lobby. Start after host approval and readiness from both seats. Give the room a shareable endpoint and copy button. Reserve room in the join screen for nearby rooms and QR.
- [x] Keep QML's active board driven by the latest committed position. When a guest sends an intent, show the selected move as pending, block a second intent and wait for confirmation before committing visuals or sound. A rejected intent clears pending selection and displays a short reason. Promotion must be complete before a move is sent.
- [x] Identify an action by match ID, server-bound seat, request UUID and expected state revision. Include an expected ply and UCI coordinate move for moves. Use a monotonically increasing revision for game mutations and increment ply for moves only. Clock samples and heartbeats carry the current revision. A new connection or a reconnect pause changes the connection generation or session phase while leaving the game revision intact. Validate the move, turn and time on the host. Apply the same rules to host moves via the same command path.
- [x] Measure elapsed time on the host with a monotonic timer and use integer milliseconds on the wire. Apply increment once to the mover. Send both remaining times and the running side at committed transitions and in periodic live samples. The guest interpolates locally for display, snaps to authoritative time on reconnect and shows results after host confirmation. Resolve timeout and an incoming move using the host's deadline and command order. Cover checkmate, castling, en passant, promotion, draw claims, draw offers, resignation and automatic game endings.
- [x] Map disconnect and explicit **Save and leave** to pause. Use a confirmed **Resign** action for forfeits. Require mutual consent for draw and rematch. A rematch creates a new match ID. Keep Undo and Redo unavailable in LAN matches. Personal visual and audio settings remain per-device. Store completed games in the existing Library and PGN flow without mixing LAN results into statistics against the computer.
- [ ] Test the room at 320 px, phone portrait and landscape, and a wide desktop window. Use keyboard and touch, test long translated labels, and keep the clocks and connection status visible during narrow layout changes.

**Exit criterion** · Both colors complete a timed game across two devices and retain identical legal history, result and clocks. Existing same-device, Practice and Serious modes continue to pass their tests.

### 3. Make disconnects and resume safe

| State | Authority and input |
| --- | --- |
| Lobby | Host approves the guest, both seats confirm readiness |
| Running | Host owns the clock and accepts valid game actions |
| Reconnecting | Host freezes at detection, the guest shows the confirmed board, input is locked |
| Synchronizing | A new connection proves the seat, replaces the old socket and applies the host snapshot |
| Countdown | Both acknowledge the same snapshot revision, host schedules a three-second restart |
| Saved or finished | A saved match can be restored by its original host. A finished match retains its result and stopped clocks |

- [x] Start with a heartbeat every 2 seconds and a silent-loss deadline of 6 seconds. Use graceful socket loss immediately. Suspend or background events trigger a best-effort pause and checkpoint, with heartbeat as fallback. Verify these defaults on phones before release. If a timeout already became official, preserve the result. A disconnect alone never awards a win.
- [x] Reconnect immediately to the last endpoint, then back off at roughly 0.5, 1, 2 and 4 seconds with jitter and cap subsequent retries at 5 seconds. Resolve the saved room ID again when discovery is available or the network changes. Resume promptly after foregrounding. After 60 seconds, offer **Retry**, **Keep waiting** and **Save and leave**. Keep manual endpoint entry available. Retry only transient failures.
- [x] Persist accepted request ID, payload identity, revision, move/result and clock snapshot together via an atomic `QSaveFile` replacement before acknowledging an authoritative mutation. Reuse the current saved-game location conventions and legal-move replay, with a separate versioned LAN recovery record. Leave existing Library records readable. Resolve an already accepted request before checking the expected revision. The same ID and payload returns the prior result, and a different payload under that ID is rejected.
- [x] Persist one unconfirmed outgoing intent and its UUID before sending. On resume, the host reports its disposition along with the snapshot. If it was unseen and is still valid, retry with the same UUID after the session is ready. If its expected revision is stale, clear it and show the current board. Guests discard messages from prior connection generations.
- [x] Send a full snapshot of the starting position, ordered UCI move history, revision, ply, side to move, time control, both clocks, pending draw state and any final result. Reconstruct the position and repetition count through legal replay. Verify snapshot bounds and a canonical state digest, then acknowledge the exact revision and connection generation. Use a separate countdown generation so a delayed message cannot resume a cancelled countdown. A fresh countdown starts only once both seats are synchronized. A loss during the countdown cancels it. Guest input unlocks on the host's `Running` state.
- [ ] Checkpoint running clocks about every 5 seconds and on successful application lifecycle saves. Restore the last committed checkpoint after process death. In a healthy foreground run, target at most 5 seconds of clock rollback plus save latency. Time spent with the host unavailable is paused. Keep credentials in the private recovery record with owner-only permissions and exclude them from the Library and shared exports.
- [ ] On failed authoritative writes, keep the last committed move/result and pause with a visible save error. Retry safely without replaying the action twice. Test truncation, corrupt records, interrupted replacement, disk-full and denied-write errors. Reopening the host app must recover the same identity and match ID. The guest can review its last confirmed board while waiting for the original host.

**Exit criterion** · A disconnect after commit and before acknowledgement results in exactly one move and one increment after recovery. Also pass the complementary pre-commit case, restart both apps, recover after host IP changes, and restore an ended game without restarting its clock.

### 4. Add nearby rooms and QR

- [x] Register and resolve `_chess37._tcp` over DNS-SD/mDNS. Advertise the protocol major, public room UUID, display label and availability. Keep full rooms resolvable by saved ID, and hide them from public join results. Deduplicate across addresses and interfaces. Cancel browsing and stop advertising when the corresponding UI or room closes. [DNS-SD, RFC 6763](https://www.rfc-editor.org/rfc/rfc6763) · [mDNS, RFC 6762](https://www.rfc-editor.org/rfc/rfc6762)
- [ ] Use the shared Qt UDP DNS-SD transport, with Android Wi-Fi multicast handling where needed. Verify multicast, local-network permissions and interface changes on each target platform. Document the direct-address fallback for unavailable services and blocked multicast. Check Android permission behavior for the target SDK and Apple Bonjour and local-network declarations when adding those builds. [Android NSD](https://developer.android.com/reference/android/net/nsd/NsdManager) · [Android local-network permissions](https://developer.android.com/privacy-and-security/local-network-permission) · [Windows DNS-SD](https://learn.microsoft.com/en-us/windows/win32/api/windns/nf-windns-dnsservicebrowse) · [Apple local-network privacy](https://developer.apple.com/documentation/technotes/tn3179-understanding-local-network-privacy)
- [x] Use a versioned Chess37 invitation payload with endpoint candidates, room UUID, the full host pin and an expiring one-time join token. Generate the code on the host and scan it on mobile, using an offline QR capability. Provide an accessible text alternative with an endpoint and host verification details. Parse the invitation with strict bounds and show the target room before connecting. Never put seat reconnect credentials in the QR.
- [x] Prefer nearby rooms on the join screen. Keep **Scan QR** and **Enter address** available with zero results. Provide specific recovery text for a denied permission, an expired invitation, unsupported versions and an unreachable host. On guest Wi-Fi with client isolation, explain that the devices need a network that permits direct connections. A generic timeout should say the host could not be reached and list likely checks without claiming a particular network policy was detected.

**Exit criterion** · Discover and join across the three target platforms, then repeat with multicast blocked and confirm that QR and manual TCP still work where unicast remains reachable.

### 5. Release validation and implementation order

| Check | Acceptance |
| --- | --- |
| Protocol and trust | Invalid input, stale revisions, duplicate messages, wrong seats, changed pins and expired tokens cannot mutate the match |
| Fault injection | Repeatable tests cover lost acknowledgement, disconnect during countdown, snapshot mismatch, clock checkpoint and storage failure |
| Hardware | Linux ↔ Windows, Android ↔ Linux, Android ↔ Windows and Android ↔ Android, with roles reversed and no internet uplink |
| Network and lifecycle | Exercise IPv4 and IPv6 where available, Ethernet mixed with Wi-Fi, hotspot, blocked multicast and guest isolation, phone lock/background, app termination, and host IP change |
| Existing features | CTest passes for Qt UI, startup, engine and storage. Windows runtime packaging and signed Android APK tests also pass |
| Installed packages | Run one direct join and reconnect on the installed packages. Confirm the test at 320 px on Windows and Android and record network and platform details for failures |

- [ ] Group implementation into reviewable commits by dependency. Start with probe and protocol tests, then direct authenticated sessions and the lobby, authoritative match handling, restart and reconnect tests, discovery and QR, and finally package/physical-device coverage. Attach the relevant test result to each milestone.
- [ ] Record the tested platform matrix and measured reconnection and clock behavior before opening the feature in a stable release. Keep version bumps, tags and pushes separate from implementation.
