# State: ESP-Remote-Server-Manager
Updated: 2026-12-06

## Current focus
Hardware testing of the committed review fixes, starting on the ESP8266; then the ESP32 spot check before merging into `main`.

## Last done
- 2026-12-06: Pushed `a75c5cc`; deleted the merged `feature/telegram-features` on GitHub. Branches now: `main` and `feature/platformio-multichannel`.
- 2026-12-06: Conventions v1 and privacy rules adopted; STATUS.md split into this file, docs/boards.md, docs/decisions.md and docs/history/; private values replaced with placeholders in the current files.
- 2026-12-04: Review fixes committed (not flashed anywhere yet); bot token scrubbed from all git history.
- 2026-10-20: ESP8266 device registry and /scan; scan-loss fix; `/add` by MAC. Flashed on the ESP8266.

## Next
1. Flash the review fixes on the ESP8266 and run TESTS.md section G, plus F13 (`/add <name> <mac>`). Waits on: owner.
2. TESTS.md section B on the ESP32, including B12 and B13. Waits on: owner connecting the ESP32.
3. Merge `feature/platformio-multichannel` into `main` once B passes (`main` is 6 commits behind). Waits on: owner's say.
4. Open review items in docs/review-2026-10-20.md: two owner decisions first (LED polarity, `/scan` with one argument). Waits on: owner.
5. TESTS.md section C (C3 relay and sense pins), D (real hardware), E (restarts, slow polls). Waits on: owner.
6. Optional A16 to A19 (button wiring) on the ESP8266, only if a relay is wired to a power button. Waits on: owner.
7. Before the repo goes public: revoke/rotate the bot token; rotate the old Wi-Fi password if that network is still used; rewrite history to drop the old Wi-Fi credentials, Telegram ID and MAC from the 2026-07 plan files (first added in `f366914`, `8df8705`, `7d8c6bb`); full-history privacy scan. Waits on: owner's OK, then Claude.

## Where to look
- CLAUDE.md: rules, conventions, privacy rules, doc map.
- docs/TESTS.md: the tests still to run.
- docs/boards.md: what is flashed on each board, test rig, board limits.
- docs/decisions.md: decided against or deferred; how the work is done.
- docs/review-2026-10-20.md: open review items.
- docs/log.md: one line per finished task; docs/history/: detailed records.
- docs/superpowers/plans/2026-10-04-platformio-multichannel.md: the agreed plan (R1–R9, D1–D11).
