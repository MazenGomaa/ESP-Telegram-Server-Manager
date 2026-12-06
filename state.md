# State: ESP Telegram Server Manager
Updated: 2026-12-06

## Current focus
Hardware testing of the review fixes, starting on the ESP8266; then the ESP32 spot check.

## Last done
- 2026-12-06: MIT license added (`LICENSE`, README section). Committed locally, not pushed.
- 2026-12-06: Renamed to ESP Telegram Server Manager (README, code comments); new private repo `MazenGomaa/ESP-Telegram-Server-Manager` created, both branches and the tag pushed. The local folder keeps its old name for now. Pre-rewrite backup deleted.
- 2026-12-06: History rewritten locally: old Wi-Fi credentials, Telegram ID, MACs, network name and LAN IPs replaced with placeholders in every commit; full-history scan clean. All commit IDs changed; IDs in the docs updated. Not yet on GitHub.
- 2026-12-06: `main` fast-forwarded to `feature/platformio-multichannel` (the two are level). Owner deleted the old GitHub repo.
- 2026-12-06: Conventions v1 and privacy rules adopted; STATUS.md split into this file, docs/boards.md, docs/decisions.md and docs/history/.
- 2026-12-04: Review fixes committed (not flashed anywhere yet); bot token scrubbed from history.

## Next
1. Optional: rename the local folder to `ESP-Telegram-Server-Manager` (close VS Code and Claude first; `.vscode` paths and `.pio` then need a rebuild, as after the 12-04 move). Waits on: owner.
2. Flash the review fixes on the ESP8266 and run TESTS.md section G, plus F13 (`/add <name> <mac>`). Waits on: owner.
3. TESTS.md section B on the ESP32, including B12 and B13. Waits on: owner connecting the ESP32.
4. Open review items in docs/review-2026-10-20.md: two owner decisions first (LED polarity, `/scan` with one argument). Waits on: owner.
5. TESTS.md section C (C3 relay and sense pins), D (real hardware), E (restarts, slow polls). Waits on: owner.
6. Optional A16 to A19 (button wiring) on the ESP8266, only if a relay is wired to a power button. Waits on: owner.
7. Before the repo goes public: revoke the bot token in @BotFather (old copies outside GitHub may hold it), put the new one in `src/secrets.h`, reflash. Delete old clones or backups from before 2026-12-06. Waits on: owner.
8. Once the work is merged for good, `feature/platformio-multichannel` can be deleted to leave only `main`. Waits on: owner.

## Where to look
- CLAUDE.md: rules, conventions, privacy rules, doc map.
- docs/TESTS.md: the tests still to run.
- docs/boards.md: what is flashed on each board, test rig, board limits.
- docs/decisions.md: decided against or deferred; how the work is done.
- docs/review-2026-10-20.md: open review items.
- docs/log.md: one line per finished task; docs/history/: detailed records.
- docs/superpowers/plans/2026-10-04-platformio-multichannel.md: the agreed plan (R1–R9, D1–D11).
