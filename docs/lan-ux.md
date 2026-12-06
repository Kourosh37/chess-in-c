# Chess37 local-network play · UI and UX plan

Design for two people who are already on a reachable local network. They should be able to start playing without understanding IP addresses, tell whose turn it is at a glance, and recover the same game after an interruption. This plan accompanies the [LAN implementation TODO](../TODO.md#local-network-multiplayer-for-chess37).

## References and design decisions

- Take the pre-match rules summary from Chess.com friend challenges. Show time control and sides together so both players know what they are accepting. [Chess.com friend challenges](https://support.chess.com/en/articles/8588467-how-do-i-play-a-friend)
- Take the visible **Create room** and **Join game** paths from Mario Kart. Show a short list of nearby rooms with one row per room, a stable selection and a direct connection fallback. [Nintendo local multiplayer guide](https://en-americas-support.nintendo.com/app/answers/detail/a_id/29175/)
- Take the explicit incoming approval from AirDrop. The host can see the request and approve or decline it in the lobby. Show the guest that approval is pending. [Apple AirDrop guide](https://support.apple.com/en-lamr/guide/iphone/iphcd8b9f0af/ios)
- Keep the Chess37 identity. Reuse its evergreen surfaces, jade accent, board themes, piece previews and existing typography. Use accent color for the primary action and active turn. Use a stronger border and plain text for attention states. Keep decoration out of the playing area.

## Player routes

1. **Host a game.** Home → **Play on local network** → **Create room** → choose time and color → **Open room**. The lobby shows the rules, room name, waiting state and **Invite player**. Approving a guest counts as host readiness. The host can cancel before approving, or leave with an explicit confirmation once paired.
2. **Join a game.** Home → **Play on local network** → **Join game** → select a nearby room, scan the QR, or enter an address → verify the host and review the rules → **Ready** after approval. Keep the chosen room and method visible during the request. Confirmed readiness from both seats starts the match.
3. **Return to play.** On disconnect, keep the current board and show status in its usual place. After verification and synchronization, show a three-second countdown in that same area, then restore input and focus. Reopened apps use **Continue LAN game** to restore the previous role and match.
4. **Finish or save.** The match actions menu contains **Offer draw**, **Resign**, and **Save and leave** when valid. Saving clearly describes that the game is paused and how to continue. At the end, show the result and reason on the board screen, with **Rematch** and **Review game**. A rematch starts when both players agree.

```text
Home
├─ Continue LAN game → Restore seat → Synchronize → Countdown → Match
└─ Play on local network
   ├─ Create room → Set rules → Lobby → Approve guest → Host ready
   └─ Join game → Nearby room / QR / Address → Verify → Guest ready

Both ready → Match
Match → Connection lost → Reconnect → Synchronize → Countdown → Match
  ├─ Save and leave → Home → Continue LAN game
  └─ Result → Rematch request or Library review
```

## Screen inventory

| Surface | Dominant content and action | Secondary actions and feedback |
| --- | --- | --- |
| Home | One **Play on local network** entry with “Two devices on the same network” | Show **Continue LAN game** only when a recoverable session exists. Keep the existing same-device and computer entries. |
| LAN entry | Two clear choices for **Create room** and **Join game** | Each choice has one short description. If permissions are needed, ask when the user chooses the action that needs access. |
| Create room | Time-control preset and side selector, followed by **Open room** | Preselect the last LAN preferences with 5+3 and Random as the initial values. Show an honest time summary such as “5 minutes each · 3 seconds added per move.” |
| Host lobby | Room name and rules, guest slot, and **Invite player** | Put QR and **Copy invitation** in the invite sheet. Keep address and host verification details in **Connection details**. Once a request arrives, switch the primary action to **Approve player** and show **Decline**. |
| Join game | Nearby rooms with a short name and time-control summary when available | **Scan QR** and **Enter address** stay visible during search, empty results and errors. The review step shows room identity, rules, chosen side and access verification. The ready action is enabled after host approval. |
| Match | Board, opponent and player strips, clocks, plus a reserved status line | History stays adjacent on desktop and below the board on phones. Show compact actions and current move state. The visible board and input focus survive connection updates. |
| Result | Result and reason on the same board screen | Offer **Rematch**, **Review game** and **Home**. Show who is waiting for rematch acceptance. |

### Layout and visual behavior

- Use the existing responsive player strips and time controls. Give the board priority on desktop, with clocks aligned to the player strips and move history in the side panel. On narrow portrait screens, place the opponent strip, status, board, player strip and history in that order. On short landscape screens, put the history beside the board when the width allows it.
- Reserve a single line above the board for turn and connection status. Keep its dimensions stable from normal play through reconnect and countdown. Put longer explanations and actions in a compact details sheet. Return focus to the same board square after closing the sheet or resuming play.
- At 320 × 420 logical pixels, keep both clocks, board and status inside the viewport. In very short portrait layouts, show the latest move in a compact history strip that opens a separately scrolling history panel. In taller layouts, show the history list below the board with its own scrolling area. Use safe-area padding on mobile.
- Use current palette roles for background, panel, border, text, muted text and accent. Use a single accent-filled primary button per decision, restrained motion, and visible boundaries between controls. Set clocks in tabular digits where the font supports them. Avoid global font changes for LAN screens.
- Use 48 × 48 logical pixels as the target for new mobile tap controls. Test text and icon contrast for all field and button states. Aim for 4.5:1 for normal text and 3:1 for controls and focus indicators against adjacent colors. Use the applicable WCAG 2.2 criteria as targets for the Qt interface. [W3C WCAG 2.2](https://www.w3.org/TR/WCAG22/)
- Use visible keyboard focus, a predictable Tab order, readable button names and screen-reader status announcements. Announce state changes once and avoid announcing each heartbeat or countdown tick. Pair icons and color with a text label. Honor reduced motion and provide a text route for QR invitations. [W3C WCAG 2.2](https://www.w3.org/TR/WCAG22/)

### Connection messages and recovery actions

| State | Visible text | Behavior and next action |
| --- | --- | --- |
| Searching | “Looking for nearby rooms…” | Keep both fallback methods available. |
| Empty search | “No nearby rooms found.” | Offer **Scan QR** and **Enter address**. Mention same-network checks in help. |
| Awaiting approval | “Waiting for the host to accept…” | Show the selected room and let the guest cancel. |
| Verification mismatch | “This device doesn’t match the invitation.” | Stop the connection and guide the guest to request a new invitation or check the address. |
| Connecting / offline | “Connecting…” / “Couldn’t reach the host.” | Keep entered data. Offer **Retry**, and suggest checking host availability and access to the same network. |
| Network access denied | “Allow local network access to find or join a room.” | Offer **Open settings** where available and **Back**. Show direct entry only when network access permits it. |
| Move pending | “Confirming your move…” | Preserve the confirmed board and highlight the selected squares softly. Play move sound once after confirmation. |
| Disconnected | “Connection lost. Reconnecting…” | Keep board and clock values visible. Show **Clocks paused** once confirmed by the host. Lock move input. |
| Reconnect time elapsed | “Still waiting for the host.” | Offer **Retry**, **Keep waiting** and **Save and leave**. Put address changes in **Connection details**. |
| Restoring and countdown | “Syncing game…” → “Resuming in 3…” | Restore the board and clocks from the host. Cancel the countdown if the connection drops again. |
| Version mismatch | “Both devices need a compatible Chess37 version.” | Show local and remote versions when known. Offer **Back**. |

## Delivery and design acceptance

1. Build low-fidelity mockups of desktop and phone layouts with sample data for room, match, empty search, disconnect and result. Review screen order and hierarchy before wiring networking. Use the existing `ActionButton`, `ClockPicker`, `ChessBoard` and match history in implementation.
2. Implement direct entry, room and match flows first. Attach the status and input rules to the C++ session as planned in the technical TODO. Add nearby discovery and QR to the same join surface when their backend is ready.
3. Verify with two people on their own devices. A first-time host should reach the open lobby without help. A guest should find a nearby room or an alternative even when search is empty, understand the proposed time, and know when the host still needs to approve.
4. Test desktop and mobile layouts at 320 × 420, 390 × 844, 680 × 430 and 1240 × 860, with long text and enlarged system fonts. Verify touch and keyboard use, contrast, safe focus, reduced motion and assistive feedback. Confirm that layout changes and connection state never reposition the board during a match at a fixed window size.
5. Interrupt a live match and allow it to recover. Verify that both players can tell when input is locked, pending moves and sounds happen once, clocks resynchronize, and automatic recovery returns to live play while both apps remain open. After a full restart, verify that Continue restores the right room and seat. Check that the end state and a rematch request are clear on both devices.
