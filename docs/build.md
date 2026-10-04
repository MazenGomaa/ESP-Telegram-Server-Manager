# Build, test, flash

## Commands

```
pio test -e native              # unit tests for lib/core, on the PC, no board needed
pio run -e esp32c3              # compile one environment (also: esp32, esp8266)
pio run -e esp32c3 -t upload    # flash over USB
pio run -e esp32c3 -t upload --upload-port <device-ip>   # OTA, after sending /ota to the bot
pio device monitor              # serial monitor, 115200 baud
```

To run a single test, filter by name: `pio test -e native -f test_core`.

## Things to know

- **Libraries are fetched automatically** from `lib_deps`: `AsyncTelegram2`, `WakeOnLan`, and `ESPping` (ESP8266 only). `ArduinoOTA`, `Preferences` and the ESP-IDF/lwIP headers come with the platform packages.
- **ESP32 environments are pinned to the pioarduino platform** (arduino-esp32 core 3.x), not the official `platformio/espressif32` (still core 2.x). The project was hardware-tested on core 3.x. Don't switch platforms casually.
- **`board =` values are generic defaults** (`esp32-c3-devkitm-1`, `esp32dev`, `nodemcuv2`). Confirm the real dev board with whoever is flashing.
- **Native-USB-only boards** such as the C3 Super Mini need the USB CDC `build_flags` in `platformio.ini` for Serial output.
- **A build needs `src/secrets.h`**, which is gitignored. If it's missing, copy `src/secrets.h.example` to it. Placeholder values are enough for a compile check.
- **ESP32 partition table is `min_spiffs.csv`**: 1.9 MB app slots with OTA kept, assuming 4 MB flash. A device still on the default table must be flashed once over USB; a partition table can't be changed by OTA.

## Verification

- Native tests cover `lib/core/` only: parsing, validation, formatting, and (once added) channel logic.
- Telegram, Wi-Fi, ARP, NVS and real GPIO behaviour can only be verified on hardware, by the owner.
- After any code change: run the native tests and compile all three environments.
- **Never run an `upload` target unless asked.**

## The owner's Windows machine

- `pio` is not on `PATH`. Use `%USERPROFILE%\.platformio\penv\Scripts\pio.exe`.
- **Run it from PowerShell, not Git Bash.** Under Git Bash the ESP-IDF tool installer aborts with "MSys/Mingw is not supported" and the RISC-V (C3) toolchain never installs.
- Compiler errors go to stderr. To capture them in PowerShell: `cmd /c "<pio.exe> run -e <env> 2>&1"`.
- The first build of an environment downloads its toolchain and can take 10+ minutes. Run it in the background.
- The native tests use the MSYS2 `g++` already on `PATH`.

## Legacy sketch

`legacy/WoL/` opens directly in Arduino IDE. It needs its own `secrets.h` (copy `secrets.h.example`) and the `AsyncTelegram2`, `WakeOnLan` and (ESP8266) `ESPping` libraries from the Library Manager. It is frozen at single-relay behaviour.
