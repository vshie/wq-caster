# WQ Caster firmware

The specification is `../planning.md`. There are two programs, sharing all code except their main file:

| Program | Image | What it does |
|---|---|---|
| Bring-up | `bringup-factory.bin` | Tests the hardware. Run this first |
| Caster 0.4.0 | `caster-wifi-factory.bin` | Shows live readings, detects casts, records them, and serves the web page and API over Wi-Fi |

`caster-factory.bin` is caster 0.1.0, an old version without Wi-Fi. There is no need to flash it.

The bring-up program has run on the board, with no sensors connected. The caster has not run on it yet.

## Bring-up

It tests the screen, SD card, IMU, clock and any Blue Robotics sensors, then reads every sensor 5 times a second. The screen cycles through three pages, 8 seconds each: test results, live readings, spinning logo. Results are also written to the SD card every 30 seconds, and each restart overwrites them:

- `bringup/report.txt`: test results
- `bringup/samples.csv`: up to an hour of raw readings

## Caster

- **At the surface:** time, temperature, depth, unit name, water type, cast count, Wi-Fi name and address, and the battery or a warning.
- **Wi-Fi:** join `WQ-Caster-` plus four characters. There is no password. The page should open by itself, otherwise go to `http://192.168.4.1`. Opening it sets the clock, and gives the right time to casts made since power-on. It also sets the clock on the carrier board, if fitted, which then keeps the time while the unit is off. Wi-Fi is off during a cast.
- **First time:** the page asks for a unit name, the water type and a dark or light page. Run it again from the settings.
- **During a cast:** the spinning logo. It shows NOT RECORDING if the card has a problem.
- **On the card:** `config.json`, and one folder per cast in `casts/` holding `data.csv` and `meta.json`. `system/events.log` lists starts, saves, recoveries and config problems.
- `config.json` is created on first start. Edit it on the web page or on a computer. Changes made on a computer apply when the card is next read. A different pressure sensor applies after a restart.

## Before you start

- SD card: FAT32, 32 GB or less.
- Sensors go on the 4-pin **UART** socket: red 3V3, black GND, green (SCL) to TX, white (SDA) to RX. The bus needs pull-up resistors to 3.3 V, about 4.7 kΩ each. The I2C socket also works if you prefer it, and is detected automatically.
- **Check the socket's pin order against the board's labels before connecting a sensor.** Wrong power wiring can damage it.
- Every program runs without any sensors connected. In bring-up, those lines just show NO. The caster needs a depth sensor to record.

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

To try the web page on a computer, with pretend casts, at http://127.0.0.1:8080:

    g++ -std=c++17 -Ilib/core/src -isystem .pio/libdeps/caster/ArduinoJson/src lib/core/src/*.cpp test/host_server.cpp -o /tmp/host_server
    python3 tools/make_web.py /tmp/page.html
    /tmp/host_server /tmp/page.html

The page is `web/index.html`, with its font in `web/roboto.woff2`. Each build packs both into `src/net/page_data.h`. The colours, logo and font follow the Blue Robotics brand guide.

After changing `assets/br-logo.png`, run `python tools/make_logo.py`. `tools/make_fonts.py` makes the screen fonts from `assets/Roboto-Medium.ttf`.

## Libraries

Arduino_GFX, ArduinoJson, and the Blue Robotics MS5837, KellerLD, TMP119 and TSYS01 libraries, each pinned to a commit in `platformio.ini`. The Blue Robotics libraries are MIT licensed, and the Roboto font uses the SIL Open Font License (`assets/Roboto-LICENSE.txt`). The library licences are not copied here, so include them if you distribute the firmware.
