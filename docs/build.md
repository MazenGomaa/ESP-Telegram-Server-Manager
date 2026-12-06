# Build, test, flash

## Commands

```
pio test -e native              # unit tests for lib/core, on the PC, no board needed
pio run -e esp32                # compile one environment (also: esp32c3, esp8266)
pio run -e esp32 -t upload --upload-port <serial-port>    # flash over USB (COMx on Windows)
pio run -e esp32 -t upload --upload-port <device-ip>     # OTA, after sending /ota to the bot
pio device monitor              # serial monitor, 115200 baud
```

To run a single test, filter by name: `pio test -e native -f test_core`.

## Things to know

- **Libraries are fetched automatically** from `lib_deps`: `ArduinoJson`, `WakeOnLan`, and `ESPping` (ESP8266 only). `AsyncTelegram2` is not fetched: a patched copy of 2.3.4 lives in `lib/AsyncTelegram2/` (see [platform-notes.md](platform-notes.md)). `ArduinoOTA`, `Preferences` and the ESP-IDF/lwIP headers come with the platform packages.
- **ESP32 environments are pinned to the pioarduino platform** (arduino-esp32 core 3.x), not the official `platformio/espressif32` (still core 2.x). The project was hardware-tested on core 3.x. Don't switch platforms casually.
- **`board =` values are generic defaults** (`esp32-c3-devkitm-1`, `esp32dev`, `nodemcuv2`). Confirm the real dev board with whoever is flashing.
- **The `esp32c3` environment sends Serial over the chip's native USB** (`ARDUINO_USB_CDC_ON_BOOT`), because the C3 Super Mini has no USB-UART chip and GPIO20/21 are channel pins.
- **A build needs `src/secrets.h`**, which is gitignored. If it's missing, copy `src/secrets.h.example` to it. Placeholder values are enough for a compile check.
- **ESP32 partition table is `min_spiffs.csv`**: 1.9 MB app slots with OTA kept, assuming 4 MB flash. A device still on the default table must be flashed once over USB; a partition table can't be changed by OTA.

## Verification

- Native tests cover `lib/core/` only: channel behaviour, scan pacing, STUN packets, parsing, validation and formatting.
- Telegram, Wi-Fi, ARP, NVS and real GPIO behaviour can only be verified on hardware, by the owner.
- After any code change: run the native tests and compile all three environments.
- **Never run an `upload` target unless asked.**

## Checking behaviour on a connected board

The bot can only be driven from the owner's Telegram account, but a lot can be verified without it, through the serial port:

- **Boot log.** Reset the board and read Serial: it prints the relay and sense pins as found at boot, the Wi-Fi signal, the last reset reason, the Telegram connect time and "Setup done". A watchdog reset or a crash shows up here.
- **Per-message timing.** Every handled message prints `[msg] t=... age=...s handled in ...ms rssi=...`: how late it arrived, how long the handler ran, and the signal.
- **Temporary boot-time experiments.** To test a hypothesis about the network or the chip, add a clearly marked temporary block to `setup()` that runs the real code (or a variation) and prints the result, flash, read Serial, then remove it and reflash. The scan loss, the pad-hold tests and the ping errors in [platform-notes.md](platform-notes.md) were all settled this way. Clear cached state first (for example the ARP cache) or repeated runs will look better than they are.
- **`tools/serial_log.py`** reads a port for a set time with timestamps, optionally resets the board first, and keeps going when the ESP32-C3's port disappears on a reset. Run it with PlatformIO's Python (`%USERPROFILE%\.platformio\penv\Scripts\python.exe`), in the background for long captures.
- **Opening the port resets a board with a USB-UART adapter** (the ESP32) unless DTR and RTS are held low. Reading the port while `pio` uploads, or while another program has it, fails with "Access is denied".

The ESP32 dev board appears as a CH9102 serial port, the ESP32-C3 Super Mini as an Espressif USB device, the ESP8266 module as a CP2102 port. Port numbers vary per machine: check with `pio device list`.

## The owner's Windows machine

- `pio` is not on `PATH`. Use `%USERPROFILE%\.platformio\penv\Scripts\pio.exe`.
- **Run it from PowerShell, not Git Bash.** Under Git Bash the ESP-IDF tool installer aborts with "MSys/Mingw is not supported" and the RISC-V (C3) toolchain never installs.
- Compiler errors go to stderr. To capture them in PowerShell: `cmd /c "<pio.exe> run -e <env> 2>&1"`.
- The first build of an environment downloads its toolchain and can take 10+ minutes. Run it in the background.
- The native tests use the MSYS2 `g++` already on `PATH`.

## Legacy sketch

`legacy/WoL/` opens directly in Arduino IDE. It needs its own `secrets.h` (copy `secrets.h.example`) and the `AsyncTelegram2`, `WakeOnLan` and (ESP8266) `ESPping` libraries from the Library Manager. It is frozen at single-relay behaviour.
