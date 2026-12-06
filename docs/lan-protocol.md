# Chess37 LAN protocol

Version 1 runs on a TLS connection. A frame starts with a four-byte unsigned big-endian size followed by a UTF-8 JSON object. The receiver bounds the body to 1 MiB, checks its version and type, and processes frames in order. Unsupported major versions close the connection with an error. QR invitations and reconnects verify the complete SHA-256 certificate fingerprint before sending any credential. A typed room code looks up an open room on the local network and checks the first 48 bits of its presented certificate's SHA-256 fingerprint. The guest records the full fingerprint for reconnects. Host approval still applies to every new player.

## Pair and start

- `Join` carries a display name and optionally a room UUID and a one-time invitation token. The host approves the request. The guest receives `Approved` with its private seat credential and the initial snapshot, then sends `Ready`.
- `Snapshot` carries the authoritative state and a SHA-256 digest of its compact JSON representation. The guest verifies it and answers `Synced` with the digest. The host sends `Countdown` followed by `Running` with a current snapshot. Input is enabled only in `Running`.
- `Ping` and `Pong` detect silent loss. `Clock` carries the two clock values in milliseconds and the game revision. A sample from another revision is ignored.

## Apply an action

```json
{"version":1,"type":"Action","action":"move","value":"e2e4","request":"0186cd62-baeb-4cbc-a37f-9ea1ceaa1001","revision":0,"ply":0}
```

The host binds the actor to the connection. It checks the expected revision, ply, legality and clock, commits the resulting state and accepted request to disk, then sends `Update`. A stale or illegal action receives `Rejected` with its request UUID. The host remembers the latest committed guest request. Only one guest request can be pending. Older revisions cannot mutate the match. Draw offers, draw declines, draw claims and resignations use the same action path.

## Recover a session

```json
{"version":1,"type":"Resume","match":"69125de2-0813-429b-9e40-54e84a7facdd","secret":"<64 lowercase hex characters>"}
```

The host replaces the old authenticated connection, freezes the clocks, and starts the snapshot exchange again. A snapshot contains a match UUID, ordered UCI move history from the standard starting position, game revision, clock controls, remaining times, side assignment, draw-offer state and final result. The receiver validates history by legal replay. When a confirmation was lost after commit, the snapshot identifies the accepted request. An unseen, still-valid request can be sent again after `Running` with its original UUID.

The recovery snapshot and credentials are stored in the user's private configuration directory. The regular Library record and PGN contain game data without recovery credentials. Discovery records are public on the local link and carry room status, rules and a room UUID. They do not authenticate the host.

Automated coverage lives in [lan_tests.cpp](../tools/lan_tests.cpp). Run `ctest -R lan_encrypted_transport --output-on-failure` for direct transport, two-process play, recovery and QR tests. Set `CHESS_TEST_MDNS=1` to include multicast discovery on a suitable local interface. Installed desktop builds expose `--lan-tls-smoke-test` to check a loopback TLS exchange.
