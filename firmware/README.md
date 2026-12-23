# WQ Caster firmware

The specification is `../planning.md`. This version is **board bring-up only**: it tests the hardware and does not detect or record casts yet.

## What it does

Power it on and it tests the screen, SD card, IMU, clock and any Blue Robotics sensors, then reads every sensor 5 times a second. The screen cycles through three pages, 8 seconds each: test results, live readings, spinning logo.

The same results are written to the SD card every 30 seconds:

- `bringup/report.txt`: test results
- `bringup/samples.csv`: up to an hour of raw readings

Each restart overwrites both files.

## Before you start

- SD card: FAT32, 32 GB or less.
- Sensors go on the 4-pin **UART** socket: red 3V3, black GND, green (SCL) to TX, white (SDA) to RX. The bus needs pull-up resistors to 3.3 V, about 4.7 kΩ each. The I2C socket also works if you prefer it, and is detected automatically.
- **Check the socket's pin order against the board's labels before connecting a sensor.** Wrong power wiring can damage it.
- It runs without any sensors connected. Those lines just show NO.

## Flashing

`bringup-factory.bin` is the complete image and goes at address `0x0`. It replaces whatever is on the board.

    pip install esptool
    esptool --chip esp32s3 write-flash 0x0 bringup-factory.bin

If the board isn't found, hold BOOT, tap RESET, release BOOT and try again. Press RESET when it finishes.

## Building

    pio run                  # compile
    pio run -t upload        # compile and flash

Tests that run on a computer:

    g++ -std=c++17 -Ilib/core/src lib/core/src/core.cpp test/test_core.cpp -o /tmp/t && /tmp/t

After changing `assets/br-logo.png`, run `python tools/make_logo.py`.

## Libraries

Arduino_GFX, and the Blue Robotics MS5837, KellerLD, TMP119 and TSYS01 libraries, each pinned to a commit in `platformio.ini`. The Blue Robotics libraries are MIT licensed. Their licences are not copied here, so include them if you distribute the firmware.
