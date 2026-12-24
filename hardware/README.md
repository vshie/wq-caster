# 3D models

## `case-model/`: metal case, made for this project

- `waveshare-1.43-B-case.step`: detailed model with named parts. It includes parts from Waveshare's board model.
- `waveshare-1.43-B-envelope.step` and `.stl`: one solid at exact size, for cutting a mount pocket. Add your own clearance.
- `build_case.py`: CadQuery source. From `hardware/`, run `python case-model/build_case.py waveshare/ESP32-S3-Touch-AMOLED-1_43.stp <output dir>`.

The outside follows Waveshare's drawing to about 0.2 mm and has not been checked against a real unit. Wall thickness, the interior, and screw size and depth are estimates, so measure them before mounting by the rear screws.

## `enclosure/`: display in a Blue Robotics 2" enclosure

![Cutaway and front views](enclosure/preview.png)

`wq-caster-2in-enclosure-106277-150.step` holds the 150 mm aluminum tube, O-ring flange, clear acrylic end cap, 4-hole end cap, cased display, carrier board, standoffs and foam ring, as named parts. O-rings, locking cords and the clear cap's screws are not included.

Nothing screws into the display. The carrier board bolts to the 4-hole cap on standoffs, the display plugs onto the board's pins, and closing the tube holds the display between the board and a foam ring on the flange. The display is turned 45° so the board's holes line up with the cap's.

- **The display cannot sit against the acrylic.** The case is 48 mm across. The flange behind the acrylic opens to 46 mm at most, and to 38 mm at its front lip. The display therefore sits 1.45 mm behind the flange, with its glass 23 mm from the acrylic. The whole 36.75 mm view area shows from straight on, and part of it is hidden from an angle.
- **Side clearance is small.** The buttons reach 24.55 mm from center, inside a 25 mm tube radius. Blue Robotics lists the aluminum tube bore as 50.0 ± 0.5 mm and the acrylic one as 49.5 ± 1.5 mm, so the smallest acrylic tubes would not fit the display.
- **No room for side plugs.** With about 1 mm between case and tube, the USB-C and SH1.0 sockets cannot take a cable inside the tube. The carrier board brings the connections out of the rear headers instead.
- **Space behind the carrier board:** 96 mm from its battery connector to the 4-hole cap's inner end with the 150 mm tube, 46 mm with the 100 mm one. The standoffs leave a clear circle about 36 mm across.

To change the tube, run this from `hardware/` (needs `pip install cadquery`):

`python enclosure/build_enclosure.py <output dir> --tube 106277-100`

Tubes are `106277-100`, `-150`, `-300` (aluminum) and `100230-101`, `-151`, `-301` (acrylic). The standoff count changes with the length.

## `carrier-board/`: board behind the display, made for this project

![Rear, front and lined-up views](carrier-board/preview.png)

A 48 mm round, 1.6 mm thick board that plugs into both rear headers of the display and breaks out the sensor bus and battery. It also carries a clock with a coin cell, so the time survives a power cycle. The mechanical layout is set. **It is not a routed PCB**: there is no schematic, layout or Gerber file yet.

- `carrier-board.step`: 3D model, on the case model's axes, so the two line up when opened together
- `carrier-board-drawing.pdf`: dimensioned drawing, with a 1:1 view to print and hold against the case
- `carrier-board.dxf`: outline and hole positions, to import into a PCB layout
- `build_carrier.py` and `draw_carrier.py`: sources

Positions are from the center, looking at the rear with the USB-C port at the bottom: right, then up.

| Feature | Position (mm) | Notes |
|---|---|---|
| J1, J3: Samtec FTSH-107-04-L-D | J1 at -16.25, 0; J3 at +16.25, 0 | Male 2x7, 1.27 mm pitch, on the front. Pins go 3.07 mm into the display's sockets |
| 4 unplated holes, 3.2 mm | 0, ±21.5 and ±21.5, 0 | Match the 4-hole cap's M3 holes (43 mm circle) |
| 4 JST-GH, 4-pin, top entry (BM04B-GHS-TBT) | ±6.5, 0.45 and ±6.5, -6.2 | Plugs go in from the rear |
| Battery: JST-PH, 2-pin, top entry (B2B-PH-SM4-TB) | 0, -12.55 (body center) | Simplified shape with an estimated height |
| 2 resistors, 4.7 kΩ | 8, -12 and 8, -14 | Pull-ups for the sensor bus |
| CR1220 holder (Keystone 3000) | -8.5, 12 | The cell slides out past the board edge, 10° left of up, clear of the standoffs |
| Clock chip, MCP7940N, SOIC-8 | 6.5, 9 | Crystal at 12.6, 8.8, with its two capacitors above and below |

Stack for the 150 mm tube, from the 4-hole cap forward:

| Part | Length (mm) |
|---|---|
| M3 spacer | 2.00 |
| 2 M3x50 male-female standoffs per corner, 5.5 mm across flats (such as Würth 971500324) | 100.00 |
| Carrier board | 1.60 |
| M3x6 button-head screws (ISO 7380), heads between board and case | 1.65 |
| Display | 12.30 |
| 2 mm silicone foam ring, 42 mm inside and 47 mm outside, compressed | 1.45 |

The 100 mm tube takes one standoff per corner and the 300 mm tube takes five.

**What holds the display on:** in the tube, it can move forward at most 1.45 mm, even if the foam were crushed flat, so at least 1.6 mm of pin stays in the sockets. With the tube open, only pin friction holds it. Harwin's similar 1.27 mm sockets are rated at [0.1 N or more per pin](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/319/Archer_Series_Cat.pdf), so about 2.8 N in total. That is enough to handle it carefully, not enough for a knock.

### Wiring

![Carrier board wiring](carrier-board/netlist/pinout.png)

All four sensor connectors share the firmware's sensor bus. The other 21 header pins are not connected.

| Net | Display header pins | Board connections |
|---|---|---|
| `+3V3` | J3 pins 1 and 13 | Pin 1 of J4 to J7, R1, R2, U1 pin 8, C3 |
| `SENSOR_SCL` (GPIO43, marked TX) | J3 pin 11 | Pin 2 of J4 to J7, R1, U1 pin 6 |
| `SENSOR_SDA` (GPIO44, marked RX) | J3 pin 9 | Pin 3 of J4 to J7, R2, U1 pin 5 |
| `GND` | J3 pin 7, J1 pin 6 | Pin 4 of J4 to J7, J2 pin 2, connector mounting tabs, U1 pin 4, BT1 -, C1 to C3 |
| `BAT+` | J1 pin 2 | J2 pin 1 |
| `VBAT_RTC` | None | BT1 +, U1 pin 3 |
| `RTC_X1`, `RTC_X2` | None | U1 pins 1 and 2, crystal Y1, C1, C2 |

J4 to J7 are the connectors marked I2C 1 to 4, and J2 is the battery connector. The JST-GH order is [Blue Robotics' standard](https://bluerobotics.com/?p=120973). That standard puts 5 V on pin 1. This board supplies 3.3 V, because the display has 5 V only while USB is plugged in. Blue Robotics lists its Bar pressure sensors for [2.5 to 5.5 V](https://bluerobotics.com/?p=227172). Check any other sensor before using it.

**Clock:** a Microchip MCP7940N on the sensor bus at address 0x6F, which none of the sensors use (0x40, 0x48, 0x76, 0x77). It draws about 0.9 µA from the coin cell, and only while the unit is off, so a 35 mAh CR1220 should last about 4 years. The [datasheet](https://microchip.com/en-us/product/MCP7940N) asks for a crystal with 6 to 9 pF load capacitance and advises against 12.5 pF ones, so Y1 is a 6 pF part (Abracon ABS07-120-32.768KHZ-T). C1 and C2 are 6 pF, which assumes about 1.5 pF of stray capacitance on the board. The caster firmware reads it at power-on and sets it at every sync, from version 0.4.0. This has only been tested with a simulated chip.

Files in `carrier-board/netlist/`:

- `carrier-board.net`: KiCad netlist. In the PCB editor, use File > Import > Netlist.
- `wq-caster.pretty/`: footprint for J1 and J3. Add it as a footprint library named `wq-caster` first, and place both headers on the side facing the display.
- `pin-table.csv`: all 28 header pins with position, label text and net
- `build_netlist.py` and `draw_pinout.py`: sources. The build stops if a pin disagrees between Waveshare's schematic and the label on the back of the unit.

**Do not swap in KiCad's stock 2x7 header.** The two connectors meet face to face, so the stock footprint would swap the odd and even rows. The footprint here is numbered so that each pin touches the display pin with the same number.

The schematic, layout, part libraries and board numbering will follow Blue Robotics' PCB standards.

Before ordering a board:

- **Check the fit on a real unit.** Hold the 1:1 print against the case, and try a loose header in the sockets. The header body has under 0.1 mm of side clearance in the case's openings, which were traced from a drawing. Waveshare does not say how deep the sockets' contacts sit.
- **Use a 5 V 1 A supply for charging.** The display's charger is set for 2 A, all through one battery pin. The new header is rated above that, but Waveshare does not state a rating for its sockets, and similar ones are typically 1 A. A 1 A supply should give roughly 1.0 to 1.3 A into the battery, which is an estimate.
- **Check the clock's accuracy.** The two crystal capacitors are a calculation. Compare the first board's clock with a good reference over a few days, then adjust the capacitors or the chip's trim setting.
- **Check battery polarity.** JST-PH battery leads have no standard polarity. The board marks `+` and `-`.

To rebuild, run these from `hardware/`: `python carrier-board/build_carrier.py carrier-board`, `python carrier-board/draw_carrier.py carrier-board/carrier-board-drawing.pdf` (needs `matplotlib`), then the enclosure script.

The JST-GH connector and coin cell holder models in `kicad-models/` come from the [KiCad library](https://gitlab.com/kicad/libraries/kicad-packages3D), under [CC-BY-SA 4.0 with an exception for use in designs](https://www.kicad.org/libraries/license/), not MIT.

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
