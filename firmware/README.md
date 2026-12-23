# WQ Caster firmware

The specification is `../planning.md`. There are two programs, sharing all code except their main file:

| Program | Image | What it does |
|---|---|---|
| Bring-up | `bringup-factory.bin` | Tests the hardware. Run this first |
| Caster | `caster-factory.bin` | Shows live readings, detects casts and records them |

Not built yet: clock sync, Wi-Fi, the web page and the API. Until then, take casts off by removing the SD card.

## Bring-up

It tests the screen, SD card, IMU, clock and any Blue Robotics sensors, then reads every sensor 5 times a second. The screen cycles through three pages, 8 seconds each: test results, live readings, spinning logo. Results are also written to the SD card every 30 seconds, and each restart overwrites them:

- `bringup/report.txt`: test results
- `bringup/samples.csv`: up to an hour of raw readings

## Caster

- **At the surface:** temperature, depth, water type, battery, cast count and any warning.
- **During a cast:** the spinning logo. It shows NOT RECORDING if the card has a problem.
- **On the card:** `config.json`, and one folder per cast in `casts/` holding `data.csv` and `meta.json`. `system/events.log` lists saves, recoveries and config problems.
- `config.json` is created on first start. Edit it on a computer. Changes apply when the card is next read, and screen rotation applies at power-on.

## Before you start

- SD card: FAT32, 32 GB or less.
- Sensors go on the 4-pin **UART** socket: red 3V3, black GND, green (SCL) to TX, white (SDA) to RX. The bus needs pull-up resistors to 3.3 V, about 4.7 kΩ each. The I2C socket also works if you prefer it, and is detected automatically.
- **Check the socket's pin order against the board's labels before connecting a sensor.** Wrong power wiring can damage it.
- Bring-up runs without any sensors connected. Those lines just show NO. The caster needs a depth sensor to record.

## Flashing

Each image is complete and goes at address `0x0`. It replaces whatever is on the board.

    pip install esptool
    esptool --chip esp32s3 write-flash 0x0 bringup-factory.bin

If the board isn't found, hold BOOT, tap RESET, release BOOT and try again. Press RESET when it finishes.

## Building

    pio run                      # compile both
    pio run -e caster -t upload  # compile and flash one

Tests that run on a computer, with simulated casts and power cuts. They need ArduinoJson, which `pio run` downloads:

    sh test/run.sh

It also draws the screens to `screens.ppm`.

After changing `assets/br-logo.png`, run `python tools/make_logo.py`. `tools/make_fonts.py` makes the screen fonts from Inter.

## Libraries

Arduino_GFX, ArduinoJson, and the Blue Robotics MS5837, KellerLD, TMP119 and TSYS01 libraries, each pinned to a commit in `platformio.ini`. The Blue Robotics libraries are MIT licensed, and the Inter font uses the SIL Open Font License. Their licences are not copied here, so include them if you distribute the firmware.
