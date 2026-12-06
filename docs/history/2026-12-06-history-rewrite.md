# 2026-12-06: second history rewrite, new GitHub repo

The owner deleted the old GitHub repo, so no copies of old commits stay there, and chose a new private repo, "ESP Telegram Server Manager".

Before that, `main` was fast-forwarded to `feature/platformio-multichannel` (the two are level).

**Rewrite.** `git filter-repo --replace-text` over every branch and the `esp32-complete` tag replaced, in every commit:

- the old Wi-Fi network name and password, and the later network name, with `<your-wifi-ssid>` / `<your-wifi-password>`
- the owner's Telegram user ID with `<your-telegram-user-id>`
- two real MACs with `AA:BB:CC:DD:EE:FF`
- four LAN addresses with `192.168.1.x` (or `192, 168, 1, 100` in code)

Commit messages and author emails were already clean. The current files were unchanged by it (same tree). A full-history scan afterwards found none of the old values, no token-shaped string, and only noreply emails.

**Every commit ID changed.** IDs quoted in the docs were updated (for example the scan fix is now `ad4ac84`, the ESP8266 registry `15e614b`, the last full ESP32 build `bcab156`). Commit messages that quote IDs were rewritten by filter-repo. Any older clone or backup has the old history and the old values: re-clone, don't pull, and delete old copies.

Still open: the bot token was never revoked; old copies outside GitHub may hold it.
