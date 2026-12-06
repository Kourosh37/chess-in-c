# TODO

## Local-network multiplayer

Let two players on reachable Wi-Fi or Ethernet devices play a friendly match without internet access, an account, or an external server. Deliver direct connection and recovery first, then add room discovery and QR invitations.

### 1. Create and join a match

- [ ] Add **Play on local network** alongside the existing same-device and computer modes. Provide **Create room** and **Join game** with a touch-friendly layout and keyboard access.
- [ ] Let the host choose color and time control before starting. Show the guest the selected rules, and let the host approve one guest before revealing the board. Give each player a fixed board orientation based on their color.
- [ ] Provide manual host address and port entry from the first milestone. Support reachable IPv4 and IPv6 addresses. Show the host's relevant interface addresses without assuming the name of the Wi-Fi or Ethernet interface.
- [ ] Put networking in a C++ session alongside the existing game controller. Add Qt Network and use asynchronous TCP with `QTcpServer` and `QTcpSocket`. Keep QML responsible for presentation and reuse the engine's legal moves, results, repetition handling, and saved-game plumbing.
- [ ] Start listening when the user creates or restores a room. Hide full rooms from the join list, but keep them discoverable by match ID for returning players. Stop listening and advertising when the room closes. Support local connections over Wi-Fi, Ethernet and reachable hotspots. Keep the port local to the network.

### 2. Make the host authoritative

- [ ] Define a versioned protocol with bounded, length-prefixed messages and a documented schema. Handle partial or combined TCP reads, invalid messages, incompatible versions, excess connections, and stalled handshakes. Use portable wire types and explicit units.
- [ ] Assign a stable random match ID, a seat per color, and a separate high-entropy reconnect credential per seat. Rotate or revoke credentials when appropriate and keep them out of discovery records, diagnostics and exported PGN. Protect authentication and game traffic, including on shared networks. Verify the host identity using a QR-pinned TLS fingerprint or a matching fingerprint confirmed on both devices for manual and discovered joins.
- [ ] Send move intents with the player's seat, a unique request ID, the last confirmed ply, and the coordinate move with any promotion. Check the seat, turn, ply and legality on the host. Acknowledge authoritative transitions with an ordered revision. Ignore stale messages from replaced connections.
- [ ] Let the host own the result and both clocks. Use monotonic elapsed time while running, apply increment once, and publish authoritative remaining times. The guest can interpolate for display and shows a flag or result once the host confirms it.
- [ ] Cover promotion, castling, en passant, draw claims, agreed draws, resignation and timeouts. Disable Undo and Redo for LAN play. Keep personal sound, theme and piece preferences local to each device. Save completed games in the existing Library.

### 3. Recover from lost connections

- [ ] Detect graceful disconnects and silent link loss using socket events and a bounded heartbeat deadline. Recheck connectivity when the app returns to the foreground. Define a timeout that tolerates transient packet loss and test the detection window on physical devices.
- [ ] Freeze both clocks at the host's disconnect detection time. Keep the board visible, block moves during synchronization, and show **Connection lost. Reconnecting…**. Resume from host time after both players acknowledge the restored position and the same short countdown.
- [ ] Retry the last successful endpoint first with bounded backoff. If DNS-SD is available, resolve the same match ID on the new interface or address. Always allow manual re-entry. After an initial 60-second retry window, let the user retry, save and leave, or wait. Keep disconnects from automatically awarding a win or loss.
- [ ] On reconnect, authenticate the seat and replace its previous connection. Send a complete snapshot with starting position, ordered legal moves, latest revision, clocks, side to move, time control, and any final result. Reconstruct the position and repetition state from the moves. Release input only after both clients agree on the latest revision.
- [ ] Make move submission idempotent. Persist the accepted request ID with the move and clock update, then acknowledge it. Retry an unconfirmed intent with the same ID after reconnect or process restart. If it was already accepted, return its existing result without applying it again. Reject a stale intent whose expected ply conflicts with the authoritative history.
- [ ] Store the host snapshot atomically after accepted moves and result changes and when pausing, leaving, or backgrounding. Checkpoint running clocks periodically and document the maximum clock rollback after an abrupt process death. Save the guest's seat credential and pending intent before sending. On storage failure, pause the match and surface the error before acknowledging an uncommitted transition.
- [ ] Restore the room with the same match ID and host identity after restarting the host app. Keep the last confirmed board visible on the guest while the host is unavailable. Resume once the original host and authenticated guest meet again. Restore the saved clock checkpoint and keep time stopped while the app is unavailable.

### 4. Discover rooms and share invitations

- [ ] Advertise a Chess37 DNS-SD service via mDNS. Use Android NSD, Bonjour on Apple platforms, and supported DNS-SD backends on Windows and Linux. Keep discovery independent of TCP and deduplicate results by match ID. Support multiple eligible interfaces and handle changes during a session.
- [ ] Add QR invitations with the endpoint, match ID, short-lived invitation credential and host fingerprint. Support scanning on mobile and retain manual entry for desktops without a camera. Expire unused invitations and ask the host to approve the selected guest.
- [ ] Handle Android network permissions for the active target SDK and configure local-network usage and Bonjour service declarations for iOS. Ask at the point of use and explain how to recover from a denied permission. Handle local firewall rules and distinguish no discoverable rooms, an unreachable address, an incompatible version, and denied access. If the network isolates clients, explain that direct address entry and QR also depend on device reachability.

### 5. Verify before release

- [ ] Add repeatable local tests with two sessions and controllable time and networking. Cover legal and illegal moves, malformed or oversized frames, incompatible versions, unauthorized seats, draw and timeout edge cases, and repeated or stale requests.
- [ ] Force a disconnect after an accepted move is committed and before its acknowledgement reaches the guest. Verify exactly one move and one increment, matching clocks and history, correct turn, and preserved repetition state. Also test interruption before commit, storage failure, duplicate resume connections, and an ended game that reconnects without starting its clocks.
- [ ] Test Linux ↔ Windows, Android ↔ Linux, Android ↔ Windows, and Android ↔ Android on real devices, with each side hosting. Include IPv4, IPv6 where available, mixed Wi-Fi/Ethernet, and a hotspot. Add Apple device combinations when those builds are deployed.
- [ ] Exercise disabled and re-enabled Wi-Fi, dropped packets, screen lock and backgrounding, abrupt host and guest termination, host IP change, permission denial, blocked multicast, guest isolation, and emulator or firewall failures. Verify direct join when multicast is blocked but unicast remains reachable.
- [ ] Run the existing engine, storage, desktop UI, and package smoke tests. Verify the installed packages can create and join a game, restore it after a restart, and do so on a network with internet access disabled.
