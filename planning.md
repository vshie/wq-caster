# WQ Caster firmware plan

Version 0.6, 2026-12-24. Status: Tony's decisions are in section 15. The firmware for milestones 1 to 7 is written and compiles. Its logic passes simulated tests, and the web page was checked in a computer browser against pretend casts. The bring-up program has run on the board: display, SD card, motion sensor, clock and 5 Hz timing all work (section 13). External sensors, battery readings, the Wi-Fi network and the caster program itself are still untested there.

This is the build specification for the firmware. Items marked **[default]** are choices made while writing this plan and can be changed. Items marked **[bench]** must be checked on the real board before other work depends on them.

## 1. What the device does

The WQ Caster is a sealed, battery-powered profiler. An external device lowers it into the water and brings it back. It has no usable buttons or touch once assembled, so it works out for itself when a cast starts and ends, and everything else happens over its own Wi-Fi network.

1. **Power on:** show live temperature and depth, using the water density set in a config file on the SD card.
2. **Enter the water:** start a cast, record every sensor to CSV five times a second and show a spinning Blue Robotics logo.
3. **Return to the surface:** close the cast, go back to live readings and turn the Wi-Fi access point on.
4. **Join the Wi-Fi:** a phone or laptop gets a page to download casts and change settings. Opening it also sets the clock.
5. **Late time sync:** casts recorded since power-on, before the clock was set, are given correct times afterwards.
6. **BlueOS:** a separate extension uses the same HTTP API to set time and download casts.

**Out of scope:** controlling the winch or servo, the BlueOS extension itself (only its API is defined here), conductivity (only room for it), touch input, and cloud upload.

## 2. Requirements

| ID | Requirement | Section |
|---|---|---|
| R1 | Show temperature and depth on power-up | 9 |
| R2 | Read water density type from a config file on the SD card | 7 |
| R3 | Detect a cast without any user input | 5 |
| R4 | Record every sensor at 5 Hz during a cast and log to CSV | 4, 6 |
| R5 | Record only while casting | 5 |
| R6 | Log accelerometer, gyro and battery state | 4, 6 |
| R7 | Give each cast a unique ID and a timestamp | 6 |
| R8 | With no clock, log time since boot and correct it after a sync in the same power-on | 8 |
| R9 | At the surface, any device that joins the access point can download data and edit config | 10 |
| R10 | The web page syncs the clock automatically | 8, 10 |
| R11 | A BlueOS extension can set time and download data through an API | 11 |
| R12 | Show a spinning circular Blue Robotics logo during a cast | 9 |
| R13 | At the surface, show live readings, plus the current time once synced | 9 |
| R14 | Never need the touch screen or buttons | all |

## 3. Hardware

**Board:** Waveshare ESP32-S3-Touch-AMOLED-1.43, metal case version. 16 MB flash, 8 MB PSRAM, 466 × 466 round AMOLED.

| Function | Pins or address | Notes |
|---|---|---|
| Display (QSPI) | CS 9, CLK 10, D0–D3 11–14, RST 21 | Controller is SH8601 or CO5300. Detect at boot |
| Onboard I2C | SDA 47, SCL 48 | 10 kΩ pull-ups on the board |
| IMU, QMI8658 | 0x6B | Confirmed on the board |
| Clock, PCF85063 | 0x51 | Assume no backup cell. See section 8 |
| Carrier board clock, MCP7940N | 0x6F on the probe bus | With coin cell. See section 8 |
| Touch, FT3168 | 0x38 | Not used. Leave uninitialised |
| microSD | D3/CS 38, CMD/MOSI 39, D0/MISO 40, CLK 41 | Use 1-bit SDMMC, with SPI as fallback |
| Battery sense | GPIO4 | Reads VCC through a 200k/100k divider. See section 4.4 |
| Probe I2C | SCL 43, SDA 44 | The UART socket, reused. See below |

### Probe wiring [default]

Put the Blue Robotics sensors on their own I2C bus, using the board's 4-pin SH1.0 **UART** socket instead of its I2C socket. That socket carries 3V3, GND, GPIO43 and GPIO44, so one cable still does the job.

- A fault on the probe cable then can't take down the IMU and clock, and IMU traffic can't delay the probe.
- Use GPIO43 (TX) as SCL and GPIO44 (RX) as SDA. The ESP32 boot ROM prints on TX at reset. With SDA idle high, that can't look like an I2C start.
- The bus needs pull-ups to 3.3 V. Start with 4.7 kΩ and adjust for cable length **[bench]**.
- Debug output goes over USB, not this UART.
- If this fails on the bench, move the probes to the I2C socket (GPIO47/48). There are no address conflicts. Make the pins a build setting.

Sensor cable colours: red 3V3, green SCL, white SDA, black GND. The sensors use JST GH, so an SH1.0 to JST GH adapter is needed.

### Supported probe sensors

Detect at boot by address, so the firmware does not depend on which revision is fitted.

| Sensor | Address | Chip | Identify by |
|---|---|---|---|
| Celsius R3 | 0x48 | TMP119 | Device ID register 0x0F reads 0x2117 |
| Celsius R1/R2 | 0x77 | TSYS01 | Responds, valid PROM |
| Bar30 | 0x76 | MS5837-30BA | Responds, PROM CRC valid |
| Bar30XT | 0x40 | Keller LD | Responds, valid customer ID |

Bar02 shares address 0x76 with Bar30, so `config.json` can force the model. If both pressure sensors are found, use the one named in config, otherwise Bar30.

### Assembly points that affect firmware

- Wi-Fi must get out of the housing. An all-metal enclosure will block it.
- The board has no power switch or firmware-controlled power latch. "Power on" needs an external switch, or the battery stays connected.
- Blue Robotics says the Bar30 must be dried for at least 2 hours a day and not left submerged for more than 24 hours.

## 4. Sampling

Everything is recorded at **5 Hz**, one row every 200 ms, with all sensors in the same row. One sampling task runs on a fixed 200 ms schedule and reads each sensor in turn.

| Sensor | How it is read each 200 ms | Time taken |
|---|---|---|
| Bar30 | One pressure and one temperature conversion at the finest setting | About 40 ms |
| Bar30XT | One reading | About 10 ms |
| Celsius R3 | Latest result, with the chip averaging 8 conversions every 125 ms | Under 1 ms |
| Celsius R1/R2 | One conversion | About 10 ms |
| Accelerometer and gyro | Latest filtered value | Under 1 ms |
| Battery | Average of 16 ADC readings | Under 1 ms |

This leaves plenty of spare time, so the Blue Robotics libraries can be used as they are.

### 4.1 Pressure
- The Keller library only uses the global `Wire` object, so make `Wire` the probe bus and `Wire1` the onboard bus.
- Don't use the libraries' `depth()`. It assumes fixed standard air pressure. Calculate depth as in section 5.
- The library read functions don't report a failed Bar30 or Celsius reading. Check that the sensor answers before each read, and leave the cell empty if it doesn't.

### 4.2 Temperature
- TMP119 powers up on a 1 s cycle. Set 8× averaging with no added delay, which gives a new result every 125 ms with less noise than a single conversion.
- The Celsius has a response time constant of about 0.5 s, so 5 Hz captures what it can resolve.

### 4.3 IMU
- Run accelerometer and gyro at 28 Hz, ±8 g and ±512 °/s.
- Turn on the chip's low-pass filter at 5.39% of that rate, about 1.5 Hz. Without it, faster shaking would show up as false slow motion in 5 Hz data.
- This records tilt, swing and slow rotation, not vibration.

### 4.4 Battery and charge state

The schematic settles what is possible:

- GPIO4 measures the board's **VCC** rail, not the battery directly. Voltage is the ADC reading × 3.
- On battery, VCC is close to battery voltage, so voltage and an estimated percentage are available.
- On USB, VCC comes from USB through a diode. A reading above about 4.4 V **[bench]** therefore means "external power connected", and battery percentage is unknown.
- The charger's status pin drives only an LED. Firmware can't tell charging from fully charged without a wire added to the board.

Log `battery_v`, `battery_pct` and `ext_power`. Leave `battery_v` and `battery_pct` empty on external power.

## 5. Cast detection

### Depth and the surface reference

`depth_m = (P − P0) × 100 / (density × 9.80665)`, with P and P0 in mbar and density in kg/m³.

`P0` is the air pressure at the surface. While at the surface and steady, track it as a slow median that ignores the most recent 10 s and moves no faster than 0.5 mbar per minute. **Freeze P0 for the whole cast** and store it with the cast. Slow tracking stops a gradual descent from being absorbed as weather.

There is one fast rule. Air is the lowest pressure the unit can meet, so if pressure holds steady for 5 s at more than 5 mbar below P0, P0 was taken slightly underwater and is corrected at once.

### States

| State | Display | Wi-Fi | Recording |
|---|---|---|---|
| BOOT | Live data | On | No |
| SURFACE | Live data | On | No |
| CASTING | Spinning logo | Off | Yes |
| CLOSING | "Cast saved" | Coming back on | Finishing |

A fault never stops the state machine if pressure is working. It shows as a warning and is recorded in the cast.

### Transitions [default thresholds, all in config]

- **BOOT to SURFACE:** pressure sensor found and pressure is plausible for air.
- **SURFACE to CASTING:** depth above 0.15 m for 3 readings in a row (0.6 s).
- **CASTING to CLOSING, normal:** depth at or above 0.05 m for 10 s. Readings above the surface count too.
- **CASTING to CLOSING, drift fallback:** depth at or above 0.30 m, with one-second averages varying by less than 0.01 m, for 30 s. The limit is 0.60 m if P0 is the standard value rather than a measured one. The sensor's zero can shift with temperature during a cast, so without this a cast might never end.
- **CLOSING to SURFACE:** files flushed and closed. Then set P0 again from the last steady seconds, start Wi-Fi and resume tracking. Without this reset, leftover drift could start a false cast. If the fallback rule ended the cast, also flag the next cast `p0_uncertain`, because the unit may still be slightly underwater.

Bar30XT has 9 mm steps, so its "varying by less than" limit should be 0.03 m.

### Pre-roll

Keep the last 5 s of samples in memory while at the surface. When a cast starts, write them first with `phase=pre`. This saves the entry and the first 0.15 m, which would otherwise be lost. Nothing reaches the SD card unless a cast happens.

### Edge cases

| Situation | Behaviour |
|---|---|
| Powers on already underwater | If pressure is above 1100 mbar, start a cast immediately using the last saved P0, or 1013.25 if there is none. Flag `p0_source` |
| Powers on in shallow water, or at altitude | Can't be told apart from air pressure alone. If P0 differs from the saved value by more than 30 mbar, use the new value and flag `p0_uncertain` |
| Held just below the surface | If still, the fallback may end the cast. Going deeper starts a new one |
| Bobbing in waves | The 10 s and 30 s timers restart whenever the limit is broken |
| Very short or shallow cast | Keep it and flag `short`. Never delete automatically |
| Power lost during a cast | On the next boot, close the open cast and flag `recovered` |
| Pressure sensor lost mid-cast | Keep logging the other sensors and retry. End the cast after 60 s without pressure and flag it |

"In air" is inferred from steady pressure at the surface reference. No fitted sensor detects air directly. If this proves unreliable, a wet/dry contact is the proper fix, and a conductivity sensor would do the same job later.

## 6. Data files

```
/config.json
/casts/<cast_id>/meta.json
/casts/<cast_id>/data.csv
/system/events.log
/system/open_cast.txt   (only while a cast is being written)
```

**One CSV file per cast.** At 5 Hz every sensor fits in the same row.

### Cast ID

`<device>-<boot>-<cast>-<random>`, for example `7F3A-0042-003-9C1E`. Device is the last 4 hex digits of the MAC address, boot is a counter kept in flash, and cast restarts at 1 each boot. The random part prevents a clash if flash is erased. The ID never changes, even after a time sync.

The timestamp goes in `meta.json` and the download filename:
- Synced: `20261223T193000Z_Reef-1_7F3A-0042-003-9C1E.csv`. The unit name is left out if there is none
- Not synced: `unsynced_t000183s_7F3A-0042-003-9C1E.csv`

### data.csv

One row every 200 ms. A sensor that is missing or fails leaves its cells empty.

| Column | Unit | Notes |
|---|---|---|
| `time_utc` | ISO 8601, ms | Empty until synced |
| `t_boot_ms` | ms | Time since boot. Always present |
| `phase` | | `pre` or `cast` |
| `pressure_mbar` | mbar | Absolute, unmodified |
| `depth_m` | m | Uses the cast's P0 and density |
| `temp_c` | °C | Celsius sensor |
| `ptemp_c` | °C | Pressure sensor's own temperature |
| `ax_g`, `ay_g`, `az_g` | g | Accelerometer |
| `gx_dps`, `gy_dps`, `gz_dps` | °/s | Gyro |
| `battery_v`, `battery_pct`, `ext_power` | V, %, 0/1 | Section 4.4 |

```
time_utc,t_boot_ms,phase,pressure_mbar,depth_m,temp_c,ptemp_c,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps,battery_v,battery_pct,ext_power
,183400,cast,1114.1,1.000,14.2578,14.31,0.012,-0.034,0.998,0.31,-0.12,0.05,3.92,71,0
```

### meta.json

Schema version, cast ID, device, firmware version, boot number, start and end in `t_boot_ms`, UTC start and end if known, time source, sensor models, water type and density, P0 and its source, maximum depth, row count, missed-sample count, flags, and state (`open`, `closed` or `recovered`).

### Writing safely

- The sampling task writes to a PSRAM buffer that holds at least 10 s. A separate task writes to SD, so a slow card can't delay sampling.
- Flush at least once a second. Losing power should cost no more than about 2 s of data.
- Count every missed sample and record it. Never drop silently.
- Require a FAT32 card of 32 GB or less.
- Expect about 40 KB per minute, or 2.3 MB per hour.
- Warn below 500 MB free, or a tenth of the card if that is less. Never delete old casts to make room.
- With no working card, show a clear warning on screen before the unit goes in the water. If a cast starts anyway, show NOT RECORDING with the logo.

## 7. Configuration

`/config.json` on the SD card, editable on a computer or the web page.

```json
{
  "schema": 1,
  "unit": { "name": "", "device": "7F3A", "setup_done": false },
  "page": { "theme": "dark" },
  "water": { "type": "salt", "custom_density": null },
  "pressure_sensor": "auto",
  "wifi": { "ssid": "" },
  "cast": {
    "start_depth_m": 0.15, "start_samples": 3,
    "end_depth_m": 0.05, "end_hold_s": 10,
    "fallback_depth_m": 0.30, "fallback_hold_s": 30,
    "preroll_s": 5
  },
  "display": { "brightness": 200, "units": "metric", "rotation_deg": 0 }
}
```

| `water.type` | Density |
|---|---|
| `fresh` | 997 kg/m³ |
| `salt` | 1029 kg/m³ |
| `custom` | `custom_density`, allowed range 900–1300 |

The fresh and salt values are the ones Blue Robotics uses. An empty `ssid` means `WQ-Caster-<device>`.

- **Unit name:** up to 24 printable ASCII characters, because the round display has no others. It appears on the page and display, and in `meta.json`, download filenames, `/info` and `/status`. A cast keeps the name it was recorded under.
- **Moving a card:** the unit name and network name belong to the hardware. `device` records which caster wrote the file. If a card comes from another caster, this one keeps its own names and setup state from flash, uses the other settings, and rewrites the file. A file with no `device` is taken as written.
- **Theme:** `dark` or `light`, for the web page only. It is shared by everyone who opens the page.
- **Missing file:** write one with defaults (salt water).
- **Invalid value:** keep the last good value and show a warning. Never fail to boot because of config.
- **Saving:** write a temporary file, then rename it. Keep a copy of the last good config in flash.
- **Density changes** affect later casts only. Raw pressure and P0 are saved, so old casts can be recalculated.

## 8. Time

### Principle

Every sample is stamped with time since boot, which never jumps. UTC is worked out as `utc = t_boot + offset`. A sync only has to find the offset for that boot, and all casts from that boot are then corrected.

### Sync

1. A client sends its UTC time in milliseconds to `POST /api/v1/time`.
2. The page sends several requests and uses the one with the shortest round trip, assuming half of it was the delay.
3. The firmware rejects times earlier than its own build date.
4. It stores the offset, sets the clock chips and fills in UTC for every cast that lacks it.
5. Casts that already have UTC are left alone unless the user chooses "Replace cast times" on the page, or the client sends `"reapply": true`.

`meta.json` records the source (`browser`, `blueos` or `rtc`). Logs are always UTC. The browser also sends its UTC offset so the screen can show local time.

### Casts from earlier power-ups

Time since boot restarts at every power-up, so a sync corrects only the casts made since the unit was last switched on. **Sync before switching off.** Older casts that were never synced stay labelled "time unknown", with time since boot intact.

The carrier board's clock removes that limit: a Microchip MCP7940N with a CR1220 coin cell, on the sensor bus at 0x6F. It keeps time while the unit is off, so casts have UTC from power-on, with source `rtc`.

- **Every sync sets it**, whether from the web page or BlueOS. A new board or a new coin cell therefore needs one sync before the clock is used.
- **At power-on it is used only if** it is running and its time is later than the firmware's build date. Otherwise the caster shows "Time not set" as before.
- **Accuracy:** a sync should set it to within about 0.05 s. The firmware measures how far the clock's ticks are from true seconds and keeps that in the chip's battery-backed memory. After that, the crystal's drift dominates: 20 parts per million is about 1.7 s a day. Each sync corrects it.
- **Datasheet faults handled:** the oscillator is stopped before loading a new time, and the day is written again after the month and year.
- Tested against a simulated chip only. **[bench]** Set the time, remove power for a day, and compare.

The display has a clock chip of its own (PCF85063), with no backup cell. It is set at each sync too, and used only if the carrier board's clock isn't there and its "clock stopped" flag is clear. That covers a restart without losing power.

### Applying the correction

- Never edit the CSV in place. In the background, write a new file with `time_utc` filled in, then replace the original by renaming.
- A download requested before that finishes waits for its own file to be completed first.
- Each power-up has a random token, saved with its casts. A sync goes by that rather than the boot number, which restarts if flash is erased.

## 9. Display

Two screens, no touch. Black background, large text, readable through a housing window.

**Surface**
- Temperature and depth, largest.
- Local time if synced, otherwise "Time not set" and time since boot.
- Battery percentage, or "External power". A warning takes this line when there is one.
- Wi-Fi name and address.
- Unit name, once set.
- Casts stored, and the density in use ("Salt" or "Fresh").
- Warnings in plain words: "No SD card", "No depth sensor", "Card nearly full".

**Casting**
- Spinning circular Blue Robotics logo, one turn every 4 s, at 12 frames per second or better **[default]**.
- The first board test reached only 9.2. Sending the logo in strips from fast internal memory, and only its square rather than the whole screen, replaced that. It now runs at 13.7.
- Rotate the logo live on processor core 0. Sampling runs on core 1, so the two don't compete.
- Drawing has the lowest priority. Drop frames, never samples.

**Artwork:** the 779 × 779 px transparent PNG Tony supplied on 2026-12-23. It is a single blue, so the firmware stores only its shape and draws the colour.

**Panel notes**
- Read register 0xDA: 0x86 means SH8601, anything else is treated as CO5300, which needs a 6-pixel column offset. Tony's board reads 0xFF, and shows the picture correctly as a CO5300.
- Drawing areas must start on even pixels and end on odd ones.
- Shift the picture slightly every minute and dim after 5 minutes at the surface, to limit burn-in. Movement brings the brightness back, because touch is sealed in.

## 10. Wi-Fi and web page

- Access point on at boot and at the surface, off during casts. 2.4 GHz does not carry through water, and turning it off frees processor time and battery.
- Open network with no password, address `192.168.4.1`, up to 4 clients. Anyone in range can download, change settings or delete casts, so deleting always asks for confirmation.
- A captive portal opens the page when a device joins: answer all DNS names with the device address and redirect the standard check URLs.
- **Pop-up portal windows are limited**, and file downloads may not work in them. Show "Open 192.168.4.1 in your browser" prominently and test on current iPhones and Android phones **[bench]**.
- Everything the page needs is stored in flash. No internet resources.

**Page contents**
1. Status: live readings, battery, card space, clock. Time syncs silently when the page opens.
2. Cast profile: temperature across the top, depth increasing downwards, going down and coming up drawn separately. The newest cast is shown first. Picking another cast shows it. A cast over 30 minutes loads only when asked. The page draws it from `data.csv`, so the API has nothing extra for it.
3. Casts: ID, start time, duration, maximum depth, flags, download, and delete with confirmation. "Download all" makes one ZIP in the browser.
4. Settings: unit name, page theme, water type, the name of the caster's own network, thresholds, display. The caster never joins another network.

**First-time setup.** Until `unit.setup_done` is true, opening the page starts a three-step wizard: unit name, water type, theme. Nothing is saved until Finish. It can be skipped, and then returns at the next visit. The settings can run it again.

The layout is one column on a phone and two from 960 px wide. Style follows the Blue Robotics brand guide: Roboto, and the two-colour logo on Blue Whale.

A cast that starts during a download stops it. The browser reports it as failed, because the file size is sent first. Support HTTP range requests so clients can resume.

## 11. HTTP API

Used by both the web page and the BlueOS extension. JSON unless noted. Base path `/api/v1`.

| Method and path | Purpose |
|---|---|
| `GET /info` | Device ID, firmware and API version. Used for discovery |
| `GET /status` | State, live readings, battery, clock state, card space, warnings |
| `POST /time` | Set the clock |
| `GET /config`, `PUT /config` | Read or replace the config |
| `GET /casts` | List casts, newest first. Supports `?since=<cast_id>` |
| `GET /casts/{id}` | One cast's metadata |
| `GET /casts/{id}/data.csv` | The cast's data. Supports ranges |
| `DELETE /casts/{id}` | Delete one cast |

```json
POST /api/v1/time
{ "utc_ms": 1798054182000, "tz_offset_min": -480, "source": "browser" }

200 OK
{ "ok": true, "casts_corrected": 3, "casts_still_unknown": 1 }
```

Errors return a status code and `{ "error": "code", "message": "plain text" }`. Unknown cast is 404, bad input is 400, and no SD card is 503. A cast being recorded is not listed until it is closed.

- `POST` and `PUT` need the header `Content-Type: application/json`, or they get 415.
- Use the address `192.168.4.1`, not a name, or the reply is 421. With the first rule, this stops a web page from another site changing the caster.
- `PUT /config` keeps the current value of any setting left out. If any value is invalid, nothing is saved.
- Requests are handled one at a time, so other calls wait while a file downloads.

**Notes for the BlueOS extension**
- The vehicle computer joins the caster's access point as a Wi-Fi client. BlueOS has a Wi-Fi service that can scan and connect.
- Find the caster by requesting `/api/v1/info` at 192.168.4.1.
- **Only send time if the vehicle's own clock is right.** An offline vehicle computer may have the wrong time, and it would be written into the data. Otherwise pass on time from the operator's browser.
- Check that joining the caster doesn't replace the vehicle's normal internet route **[bench]**.
- The caster disappears during a cast. Treat that as normal and retry.
- Download, check the size, and only then offer to delete.

## 12. Software structure

**Build:** PlatformIO with pioarduino 55.03.312, Arduino-ESP32 3.3.12, `qio_opi` memory and `default_16MB.csv` partitions. The kona-radar project uses the same settings on this board. Its code has no licence, so none is copied here.

**Display library:** Arduino_GFX. It supports both display controllers, and two screens with no touch don't need a full interface toolkit such as LVGL.

| Task | Core | Priority | Job |
|---|---|---|---|
| Sampling | 1 | Highest | All sensors, every 200 ms |
| Cast control | 1 | High | States, P0, depth |
| SD writer | 0 | Medium | Buffer to card |
| Web and DNS | 0 | Low | Surface only |
| Display | 0 | Lowest | Both screens |

```
wq-caster/
  src/board/     display, IMU, clock, battery (written)
  src/sensors/   Blue Robotics probes (written)
  src/storage/   SD card (written)
  src/net/       access point, DNS, web server (written)
  lib/core/      cast detection, files, config, recovery, API (written)
  lib/ui/        surface and casting screens (written)
  web/           page source, compressed into firmware (written)
  test/          tests that run on a computer
```

The cast, time, depth and config code must not depend on Arduino, so it can be tested on a computer with recorded or made-up data.

**Conductivity later:** each probe sensor implements the same interface (detect, start, collect, columns). A new sensor adds columns to `data.csv` and raises the schema version. Avoid addresses 0x38, 0x40, 0x48, 0x51, 0x6B, 0x76 and 0x77.

## 13. Build order

Each milestone ends with something that can be shown working. Milestones 1 to 7 are written and wait for the board. Passing simulated tests does not complete them.

**First board test, 2026-12-24, no external sensors connected:** CO5300 display working, SD card working, with slowest 4 kB writes of 43 ms and 114 ms on two card formats (the recording queue holds about 80 s, so this costs no samples), motion sensor and clock reading, 5.000 Hz with no missed samples and 0.5 ms worst timing error. The touch chip did not answer, which doesn't matter here. This covers milestone 1 except the battery.

| # | Milestone | Done when |
|---|---|---|
| 1 | Board bring-up | Display type detected. I2C scan of both buses recorded. SD, IMU, clock and battery all read |
| 2 | Sensors | Every fitted sensor read at a steady 5 Hz for 10 minutes |
| 3 | Logging | 30 minutes of simulated casting with no missed samples. Pulling power loses 2 s or less |
| 4 | Cast detection | Passes all section 5 cases on made-up data, then in a bucket or tube |
| 5 | Screens | Both screens work, and logging still misses nothing with the logo spinning |
| 6 | Time | A cast made before a sync gets the right UTC. Unsynced casts from before a power cycle are labelled "time unknown" |
| 7 | Wi-Fi, page and API | Join, sync, download and edit config from iPhone, Android and a laptop |
| 8 | Field test | Three real casts with correct start, end, depth and time, checked against a marked line |
| 9 | BlueOS extension | Separate project, built against section 11 |

**Recommended addition, not requested:** firmware updates over Wi-Fi. With the housing sealed, the alternative is opening it or reaching the USB port. The partition layout already allows it. If wanted, add it to milestone 7.

## 14. Risks

| Risk | Response |
|---|---|
| Sensor zero drifts, so a cast never ends or ends late | Fallback rule in section 5. Log pressure on return to air |
| Housing blocks Wi-Fi | Test range in the real housing before finalising it |
| SD card pauses cause data loss | 10 s buffer, missed-sample counter, test several cards |
| Phones handle the portal differently | Plain address always works in a browser. Test current phones |
| Wrong client clock corrupts timestamps, and sets the backed-up clock wrong until the next sync | Source recorded, time since boot always kept, time can be reapplied |
| Open Wi-Fi lets a stranger change or delete data | Accepted by Tony. Confirmation before delete, and Wi-Fi is off during casts |

## 15. Decisions made by Tony, 2026-12-23

| Topic | Decision |
|---|---|
| Recording rate | 5 Hz for all sensors. This replaces "maximum rate" |
| Wi-Fi password | None |
| Unsynced casts from before a power cycle | Left unsynced. The carrier board's backed-up clock avoids them, and each sync sets it (2026-12-24) |
| Logo | Supplied as a transparent PNG |

## 16. Sources

- [Board schematic](https://files.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.43/ESP32-S3-Touch-AMOLED-1.43.pdf)
- [QMI8658A datasheet](https://files.waveshare.com/upload/5/5f/QMI8658A_Datasheet_Rev_A.pdf)
- [PCF85063A datasheet](https://www.nxp.com/docs/en/data-sheet/PCF85063A.pdf)
- [MS5837-30BA datasheet](https://www.farnell.com/datasheets/2917217.pdf)
- [TMP119 datasheet](https://edgeworker.ti.com/lit/gpn/tmp119)
- [Celsius sensor](https://bluerobotics.com/?p=5015), [Bar30 guide](https://bluerobotics.com/learn/bar-sensors-guide/), [BarXT product page](https://bluerobotics.com/?p=219055)
- Blue Robotics libraries: [MS5837](https://github.com/bluerobotics/BlueRobotics_MS5837_Library), [Keller LD](https://github.com/bluerobotics/BlueRobotics_KellerLD_Library), [TMP119](https://github.com/bluerobotics/BlueRobotics_TMP119_Library), [TSYS01](https://github.com/bluerobotics/BlueRobotics_TSYS01_Library)
- [BlueOS extension docs](https://blueos.cloud/docs/1.2/development/extensions/), [BlueOS source](https://github.com/bluerobotics/BlueOS)
- [kona-radar](https://github.com/Williangalvani/kona-radar), another project on the same board, read for hardware lessons only
