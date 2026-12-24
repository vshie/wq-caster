# 3D models

## `case-model/`: metal case, made for this project

- `waveshare-1.43-B-case.step`: detailed model with named parts. It includes parts from Waveshare's board model.
- `waveshare-1.43-B-envelope.step` and `.stl`: one solid at exact size, for cutting a mount pocket. Add your own clearance.
- `build_case.py`: CadQuery source. From `hardware/`, run `python case-model/build_case.py waveshare/ESP32-S3-Touch-AMOLED-1_43.stp <output dir>`.

The outside follows Waveshare's drawing to about 0.2 mm and has not been checked against a real unit. Wall thickness, the interior, and screw size and depth are estimates, so measure them before mounting by the rear screws.

## `enclosure/`: display in a Blue Robotics 2" enclosure

![Cutaway and front views](enclosure/preview.png)

`wq-caster-2in-enclosure-106277-150.step` holds the 150 mm aluminum tube, O-ring flange, clear acrylic end cap, 4-hole end cap, cased display and carrier board, as named parts. O-rings, locking cords and screws are not included. The display and carrier board float: nothing holds them to the enclosure yet. They are turned 45° so the carrier board's M3 holes line up with the 4-hole cap's.

- **The display cannot sit against the acrylic.** The case is 48 mm across. The flange behind the acrylic opens to 46 mm at most, and to 38 mm at its front lip. The display therefore sits 0.5 mm behind the flange, with its glass 22 mm from the acrylic. The whole 36.75 mm view area shows from straight on, and part of it is hidden from an angle.
- **Side clearance is small.** The buttons reach 24.55 mm from center, inside a 25 mm tube radius. Blue Robotics lists the aluminum tube bore as 50.0 ± 0.5 mm and the acrylic one as 49.5 ± 1.5 mm, so the smallest acrylic tubes would not fit the display.
- **No room for side plugs.** With about 1 mm between case and tube, the USB-C and SH1.0 sockets cannot take a cable inside the tube. The rear headers can.
- **Space behind the display:** 99 mm from the carrier board's battery connector to the 4-hole cap's inner end with the 150 mm tube, 49 mm with the 100 mm one.

To change the tube, run this from `hardware/` (needs `pip install cadquery`):

`python enclosure/build_enclosure.py <output dir> --tube 106277-100`

Tubes are `106277-100`, `-150`, `-300` (aluminum) and `100230-101`, `-151`, `-301` (acrylic). `--display as-asked` puts the display against the acrylic, overlapping the flange, to show the clash.

## `carrier-board/`: board behind the display, made for this project

![Rear, front and lined-up views](carrier-board/preview.png)

`carrier-board.step` is a 3D model of a 48 mm round, 1.6 mm thick board that plugs into both rear headers. It is a mechanical model, **not a routed PCB**: there is no schematic, layout or Gerber file yet. It shares the case model's axes, so the two line up when opened together.

Positions below are from the center, looking at the rear with the USB-C port at the bottom: right, then up.

| Feature | Position (mm) | Notes |
|---|---|---|
| J1, J3: male 2x7, 1.27 mm pitch | J1 at -16.25, 0; J3 at +16.25, 0 | Rows run up and down, 1.27 mm apart. Pins stand 4 mm off the board and go 2.35 mm into the sockets |
| 4 holes, 2.4 mm | ±15.75, ±11.55 | Match the case's rear screws. Longer screws hold the board to the display |
| 4 holes, 3.2 mm | 0, ±21.5 and ±21.5, 0 | Match the M3 holes in the 4-hole end cap (43 mm circle), for standoffs |
| 4 JST-GH, 4-pin, top entry (BM04B-GHS-TBT) | ±6.5, ±5.6 | Plugs go in from the rear |
| Battery: JST-PH, 2-pin, top entry (B2B-PH-SM4-TB) | 0, -14.6 | Surface mount, so nothing pokes out the front. Simplified shape with an estimated height |
| 2 resistors, 4.7 kΩ | ±1.6, 0 | Pull-ups for the sensor bus |

Intended wiring, matching the firmware's sensor bus. All four connectors share it:

| JST-GH pin | Signal | J3 pin | J3 position |
|---|---|---|---|
| 1 | 3.3 V | 1, 13 | outer row, bottom and top |
| 2 | SCL, GPIO43 (marked TXD) | 11 | outer row, 2nd from top |
| 3 | SDA, GPIO44 (marked RXD) | 9 | outer row, 3rd from top |
| 4 | GND | 7 | outer row, middle |

The battery connector goes to J1: `+` to pin 2 (BAT, outer row, bottom) and `-` to pin 6 (GND, outer row, 3rd from bottom).

Before ordering a board:

- **Measure the case.** The header plastic has under 0.1 mm of side clearance in the case's openings, which were traced from a drawing. The screw thread (M2 assumed) and depth are also estimates.
- **M3 screw heads do not fit on the front.** The board lies flat on the metal case, so use threaded standoffs soldered or pressed in from the rear.
- **Keep the front bare and insulated**, because it touches the metal case.
- **Charging current is too high for one pin.** The display charges at up to 2 A, and all of it passes through the single BAT pin. Headers of this size are typically rated 1 A per pin ([Harwin's M50, for example](https://cdn.harwin.com/pdfs/Archer_Overview_PTM.pdf)), and the JST-PH connector is rated 2 A. Lower the charge current to 1 A or less, or charge the battery separately.
- **Check battery polarity.** JST-PH battery leads have no standard polarity. The board marks `+` and `-`.

To rebuild, run `python carrier-board/build_carrier.py carrier-board` from `hardware/`, then the enclosure script.

The connector and pin header models in `kicad-models/` come from the [KiCad library](https://gitlab.com/kicad/libraries/kicad-packages3D), under [CC-BY-SA 4.0 with an exception for use in designs](https://www.kicad.org/libraries/license/), not MIT.

## `blue-robotics/`: Blue Robotics' own files, unmodified

| File | Part |
|---|---|
| `BR-106277-*`, `BR-100230-*` | Aluminum and acrylic tubes |
| `BR-102922-998_RevB.step` | O-ring flange, sold as BR-100276-998 |
| `BR-102922-004_RevB.step` | 4x M10 end cap, sold as BR-100276-004 |
| `WTE2-P-END-CAP-R2.STEP` | Clear acrylic end cap, BR-100094 |

Source: [Blue Robotics technical reference](https://bluerobotics.com/learn/technical-reference/), downloaded 2026-12-23. These belong to Blue Robotics. **The MIT license in this repo does not cover them, or the copies inside the enclosure assembly.**

## `waveshare/`: Waveshare's own files, unmodified

- `ESP32-S3-Touch-AMOLED-1_43.stp`: bare board, without the case
- `ESP32-S3-Touch-AMOLED-1.43-B.pdf`: dimensioned drawing of the cased version

Source: [Waveshare wiki](https://www.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.43). These belong to Waveshare. **The MIT license in this repo does not cover them, or the Waveshare parts inside `waveshare-1.43-B-case.step`.** Check Waveshare's terms before redistributing them.
