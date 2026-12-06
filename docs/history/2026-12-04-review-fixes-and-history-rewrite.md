# 2026-12-04: review fixes committed, history rewritten

## Review fixes (written 2026-10-20, committed 2026-12-04, not flashed anywhere yet)

Native tests: 77 passing; all three environments compile (ESP8266 RAM 46.8%, flash 51.0%). Tests: [TESTS.md](../TESTS.md) section G. Still open from the review: [review-2026-10-20.md](../review-2026-10-20.md).

- AsyncTelegram2 vendored in `lib/AsyncTelegram2/` with a fix to a reply-reading loop that could spin for ever ([platform-notes.md](../platform-notes.md)).
- Messages older than 60 s are not run; the owner gets "Not run: ... was sent N min ago" (`core/msgage`). The boot drain stops after 30 s in all. `/restart` confirms its own message before restarting.
- `/ping` on ESP32/C3 no longer crashes if a ping session can't start. The boot pin snapshot sets the relay level before enabling the output.
- Cleanup: dead `deviceExists()`, `Channels::config()`, `PacedSweep::stop()` (and its test) removed; `globals.h` and `uptime.*` folded into `send_wol.cpp` and `commands.cpp`; stale comments and doc paths fixed.

## History rewrite: commit IDs changed

The bot token was in an old plan file on every branch and in history. It was replaced with `REDACTED_BOT_TOKEN` in all history (`git filter-repo` on a mirror clone), and commit author emails were set to the GitHub noreply address. Force-pushed: all three branches and the `esp32-complete` tag. Any other clone must be re-cloned, not pulled. The boards carry the same code; only the IDs changed.

Original IDs (before 12-04) to the current ones (after the second 12-06 rewrite, which removed CLAUDE.md): `f4a0703` → `d94c0dc`, `cc1668a` → `fec369b`, `556991a` → `87ea328`, `ad38fac` → `e463e5c`, `5d3f124` → `023063f`, `38e281d` → `fd1874b`.

The token was not revoked (owner's choice while the repo is private). The rewrite did not cover the other values in that plan file (old Wi-Fi credentials, the owner's Telegram ID, a MAC); those were removed from all history on 2026-12-06 ([2026-12-06-history-rewrite.md](2026-12-06-history-rewrite.md)).
The project folder also moved on 2026-12-04. The `.vscode` paths were updated and `.pio` was rebuilt clean; tests and all three builds passed there.
