"""Read a board's serial output for a fixed time, with a timestamp per line.

Run it with PlatformIO's Python, which has pyserial:

    %USERPROFILE%\\.platformio\\penv\\Scripts\\python.exe tools\\serial_log.py COM3 30 --reset
    %USERPROFILE%\\.platformio\\penv\\Scripts\\python.exe tools\\serial_log.py COM4 600 --out c3.log

(COM3 and COM4 are examples; find the real port with `pio device list`.)

--reset   pulse the reset line first, to capture a boot log. Works on boards
          with a USB-UART adapter (the ESP32). Do not use it on the ESP32-C3
          Super Mini: flash or power-cycle that board instead.
--out     also write the lines to this file as they arrive (useful when the
          script runs in the background and the file is read later).

The ESP32-C3's serial port is the chip's own USB, so it disappears whenever
the chip resets. The script notes the gap and keeps trying to reopen the port
rather than stopping, so the boot log after a reset is still captured.

Only one program can hold a port: stop this before flashing, and stop the
PlatformIO monitor before running this.
"""
import argparse
import sys
import time

import serial


def stamp():
    return time.strftime("%H:%M:%S")


def main():
    parser = argparse.ArgumentParser(description="Timestamped serial reader that survives the port vanishing.")
    parser.add_argument("port")
    parser.add_argument("seconds", type=float)
    parser.add_argument("--reset", action="store_true")
    parser.add_argument("--out")
    args = parser.parse_args()

    out = open(args.out, "w", encoding="utf-8") if args.out else None

    def emit(text):
        line = "%s  %s" % (stamp(), text)
        print(line, flush=True)
        if out:
            out.write(line + "\n")
            out.flush()

    end = time.time() + args.seconds
    reset_pending = args.reset
    while time.time() < end:
        port = serial.Serial()
        port.port = args.port
        port.baudrate = 115200
        port.timeout = 0.2
        port.dtr = False
        port.rts = False
        try:
            port.open()
        except Exception:
            time.sleep(0.2)
            continue
        emit("=== port open ===")
        if reset_pending:
            port.rts = True   # EN low
            time.sleep(0.2)
            port.rts = False
            reset_pending = False
        buffer = b""
        try:
            while time.time() < end:
                buffer += port.read(4096)
                while b"\n" in buffer:
                    line, buffer = buffer.split(b"\n", 1)
                    emit(line.decode("utf-8", "replace").rstrip())
        except Exception as error:
            emit("=== PORT LOST (%s) ===" % type(error).__name__)
        try:
            port.close()
        except Exception:
            pass
    if out:
        out.close()


if __name__ == "__main__":
    sys.exit(main())
