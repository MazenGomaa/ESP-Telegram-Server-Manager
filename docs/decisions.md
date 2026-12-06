# Decisions and working method

The binding design decisions (D1–D11) and reliability rules (R1–R9) are in the [current plan](superpowers/plans/2026-10-04-platformio-multichannel.md). This file holds what was decided against, and how the work is done.

## Decided against, or deferred

Do not start these without the owner asking.

| Item | Status |
|---|---|
| Run-time channel settings (`/chset`, pulse/latch mode) | Built, then removed. Wiring is compile-time in `config.h`. |
| OTA password | Dropped by the owner: the window can only be opened from his Telegram account. |
| Tables in code blocks | Dropped: his Telegram client has no fixed-width font. Lists are plain lines. |
| Hostnames in `/scan` | Deferred. Probed on his LAN: 0 of 11 hosts answered NetBIOS, 1 answered mDNS, the router has no reverse DNS. |
| Power-change notifications (message when a sense line changes) | Deferred. |
| Health-based restart instead of the fixed 10 hours | Deferred. Less pressing now that relay pins are latched through restarts. |
| Inline keyboard buttons | Deferred. |
| A separate `CHANNEL_WIRING` for the C3 | Not needed now that the C3 has five complete channels. |
| Messages older than 60 s | Not run; the owner gets "Not run: ... was sent N min ago" (owner's choice of limit and reply, 2026-10-20). |
| Commands sent during a scan | Discarded (owner's choice, 2026-10-20). |
| Scan pause and `/add` by MAC on ESP32/C3 too | Kept shared on all boards (owner's choice, 2026-10-20). |
| Revoking the bot token after the 2026-12-04 history clean-up | Not done, owner's choice while the repo is private. Revoke before it goes public. |

## How the work is done

- **Plan or discuss first** for anything that changes behaviour; the owner decides, then it is built. The agreed record is the current plan.
- **The owner tests on the board; pushes happen when he says so.** Commits: see the conventions in `CLAUDE.md` (a local file, not in the repo).
- **Flashing is fine during a test session** once he has said a board is connected, but check what is wired to it before driving new pins.
- **Questions about the chip or the network are settled by measurement**: a temporary, clearly marked block in `setup()`, read back over serial, then removed. See [build.md](build.md). `tools/serial_log.py` reads a board's serial output and survives the C3's port disappearing on reset.
- **The bot can only be driven from his Telegram account.** Serial shows what the board did, never what Telegram showed him, so say which of the two a claim rests on.
- The checkboxes in the older plan files under `docs/superpowers/plans/` were never ticked. They are historical.
