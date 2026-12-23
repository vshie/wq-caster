# 3D models

## `case-model/`: metal case, made for this project

- `waveshare-1.43-B-case.step`: detailed model with named parts. It includes parts from Waveshare's board model.
- `waveshare-1.43-B-envelope.step` and `.stl`: one solid at exact size, for cutting a mount pocket. Add your own clearance.
- `build_case.py`: CadQuery source. From `hardware/`, run `python case-model/build_case.py waveshare/ESP32-S3-Touch-AMOLED-1_43.stp <output dir>`.

The outside follows Waveshare's drawing to about 0.2 mm and has not been checked against a real unit. Wall thickness, the interior, and screw size and depth are estimates, so measure them before mounting by the rear screws.

## `enclosure/`: display in a Blue Robotics 2" enclosure

![Cutaway and front views](enclosure/preview.png)

`wq-caster-2in-enclosure-106277-150.step` holds the 150 mm aluminum tube, O-ring flange, clear acrylic end cap, 4-hole end cap and the cased display, as named parts. O-rings, locking cords and screws are not included. The display floats: nothing holds it yet.

- **The display cannot sit against the acrylic.** The case is 48 mm across. The flange behind the acrylic opens to 46 mm at most, and to 38 mm at its front lip. The display therefore sits 0.5 mm behind the flange, with its glass 22 mm from the acrylic. The whole 36.75 mm view area shows from straight on, and part of it is hidden from an angle.
- **Side clearance is small.** The buttons reach 24.55 mm from center, inside a 25 mm tube radius. Blue Robotics lists the aluminum tube bore as 50.0 ± 0.5 mm and the acrylic one as 49.5 ± 1.5 mm, so the smallest acrylic tubes would not fit the display.
- **No room for side plugs.** With about 1 mm between case and tube, the USB-C and SH1.0 sockets cannot take a cable inside the tube. The rear headers can.
- **Space behind the display:** 106 mm to the 4-hole cap's inner end with the 150 mm tube, 56 mm with the 100 mm one.

To change the tube, run this from `hardware/` (needs `pip install cadquery`):

`python enclosure/build_enclosure.py <output dir> --tube 106277-100`

Tubes are `106277-100`, `-150`, `-300` (aluminum) and `100230-101`, `-151`, `-301` (acrylic). `--display as-asked` puts the display against the acrylic, overlapping the flange, to show the clash.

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
