"""Carrier board netlist, pin table and picture, and the footprint for the headers that dock to the display.
Usage, from hardware/: python carrier-board/netlist/build_netlist.py

J1 and J3 use the display's own pin numbers: pin 11 of J3 on this board touches pin 11 of the display's J3.
KiCad's stock 2x7 pin header would swap the odd and even rows, because the two connectors meet face to face."""
import csv, os

here = os.path.dirname(os.path.abspath(__file__))
P = 1.27

# Display headers, from Waveshare's schematic (J1 and J3)
SCHEMATIC = {
    'J1': 'GPIO20/USB_P BAT GPIO19/USB_N 5V GPIO6 GND GPIO5 GPIO16 GPIO3 GPIO17 GPIO2 GPIO7 GPIO1 GPIO0'.split(),
    'J3': '3V3 GPIO18 SCL/GPIO48 GPIO38 SDA/GPIO47 GPIO39 GND GPIO40 RXD/GPIO44 GPIO41 TXD/GPIO43 GPIO46 3V3 GPIO45'.split()}
# The label on the back of the unit, read separately: rows top to bottom, seen from the rear with USB-C at the bottom
LABEL = {
    'J1': {'outer': '0 7 17 16 GND 5V BAT'.split(), 'inner': '1 2 3 5 6 19 20'.split()},
    'J3': {'inner': '45 46 41 40 39 38 18'.split(), 'outer': '3V3 TX RX GND SDA SCL 3V3'.split()}}
ALIAS = {'TX': 'TXD', 'RX': 'RXD'}

GH = 'Connector_JST:JST_GH_BM04B-GHS-TBT_1x04-1MP_P1.25mm_Vertical'
PH = 'Connector_JST:JST_PH_B2B-PH-SM4-TB_1x02-1MP_P2.00mm_Vertical'
HDR = 'wq-caster:Display_Dock_2x07_P1.27mm'
RES = 'Resistor_SMD:R_0603_1608Metric'
CAP = 'Capacitor_SMD:C_0402_1005Metric'
SENSORS = ['J4', 'J5', 'J6', 'J7']
COMPONENTS = [('J1', 'Display left header', HDR), ('J3', 'Display right header', HDR), ('J2', 'BATT', PH),
              *[(r, f'I2C {i + 1}', GH) for i, r in enumerate(SENSORS)],
              ('R1', '4.7k', RES), ('R2', '4.7k', RES),
              ('U1', 'MCP7940N-I/SN', 'Package_SO:SOIC-8_3.9x4.9mm_P1.27mm'),
              ('Y1', 'ABS07-120-32.768KHZ-T', 'Crystal:Crystal_SMD_3215-2Pin_3.2x1.5mm'),    # 6 pF load; the chip needs 6 to 9 pF
              ('BT1', 'CR1220', 'Battery:BatteryHolder_Keystone_3000_1x12mm'),
              ('C1', '6pF C0G', CAP), ('C2', '6pF C0G', CAP), ('C3', '100nF', CAP)]
NETS = {
    'GND': [('J1', '6'), ('J3', '7'), ('J2', '2'), ('J2', 'MP'), ('U1', '4'), ('BT1', '2'), ('C1', '2'), ('C2', '2'), ('C3', '2')] + [(r, p) for r in SENSORS for p in ('4', 'MP')],
    'BAT+': [('J1', '2'), ('J2', '1')],
    '+3V3': [('J3', '1'), ('J3', '13'), ('R1', '1'), ('R2', '1'), ('U1', '8'), ('C3', '1')] + [(r, '1') for r in SENSORS],
    'SENSOR_SCL': [('J3', '11'), ('R1', '2'), ('U1', '6')] + [(r, '2') for r in SENSORS],
    'SENSOR_SDA': [('J3', '9'), ('R2', '2'), ('U1', '5')] + [(r, '3') for r in SENSORS],
    # Clock. U1 pin 7 (alarm output) is not used and may float
    'VBAT_RTC': [('BT1', '1'), ('U1', '3')],
    'RTC_X1': [('U1', '1'), ('Y1', '1'), ('C1', '1')],
    'RTC_X2': [('U1', '2'), ('Y1', '2'), ('C2', '1')]}

def position(ref, n):
    """Pin position on the display: mm from center, rear view, USB-C at the bottom, right and up positive."""
    side = {'J1': -1, 'J3': 1}[ref]
    return side * 16.25 + (P / 2 if n % 2 else -P / 2), P * ((n - 1) // 2 - 3)

def label(ref, n):
    x, y = position(ref, n)
    row = 'outer' if abs(x) > 16.25 else 'inner'
    return row, 3 - round(y / P), LABEL[ref][row][3 - round(y / P)]

if __name__ == '__main__':
    for ref in SCHEMATIC:
        for n in range(1, 15):
            text = label(ref, n)[2]
            names = SCHEMATIC[ref][n - 1].split('/')
            assert ALIAS.get(text, text) in names or f'GPIO{text}' in names, (ref, n, text, names)
    pins = [p for nodes in NETS.values() for p in nodes]
    assert len(pins) == len(set(pins)), 'a pin is on two nets'
    of = {p: net for net, nodes in NETS.items() for p in nodes}

    # KiCad netlist, for File > Import > Netlist in the PCB editor
    q = lambda s: '"' + s + '"'
    out = ['(export (version "E")', '  (design (source "build_netlist.py") (tool "wq-caster"))', '  (components']
    for i, (ref, value, fp) in enumerate(COMPONENTS):
        stamp = f'00000000-0000-4000-8000-{i + 1:012d}'
        out.append(f'    (comp (ref {q(ref)}) (value {q(value)}) (footprint {q(fp)}) (sheetpath (names "/") (tstamps "/")) (tstamps {q(stamp)}))')
    out.append('  )\n  (nets')
    for i, (net, nodes) in enumerate(NETS.items()):
        out.append(f'    (net (code {q(str(i + 1))}) (name {q(net)})')
        out += [f'      (node (ref {q(r)}) (pin {q(p)}) (pintype "passive"))' for r, p in nodes]
        out[-1] += ')'
    open(os.path.join(here, 'carrier-board.net'), 'w').write('\n'.join(out) + '))\n')

    with open(os.path.join(here, 'pin-table.csv'), 'w', newline='') as f:
        w = csv.writer(f, lineterminator='\n')
        w.writerow(['ref', 'pin', 'row', 'from_top', 'label_on_unit', 'schematic', 'net'])
        for ref in SCHEMATIC:
            for n in range(1, 15):
                row, k, text = label(ref, n)
                w.writerow([ref, n, row, k + 1, text, SCHEMATIC[ref][n - 1], of.get((ref, str(n)), 'not connected')])

    # Footprint seen from the header body's side, so place it on the side facing the display
    lines = lambda layer, x0, y0, x1, y1, w: '\n'.join(
        f'  (fp_line (start {a} {b}) (end {c} {d}) (stroke (width {w}) (type solid)) (layer "{layer}"))'
        for a, b, c, d in ((x0, y0, x1, y0), (x1, y0, x1, y1), (x1, y1, x0, y1), (x0, y1, x0, y0)))
    pads = '\n'.join(f'  (pad "{n}" thru_hole {"rect" if n == 1 else "circle"} (at {0 if n % 2 else -P} {P * ((n - 1) // 2):.2f}) '
                     f'(size 1 1) (drill 0.7) (layers "*.Cu" "*.Mask"))' for n in range(1, 15))
    os.makedirs(os.path.join(here, 'wq-caster.pretty'), exist_ok=True)
    open(os.path.join(here, 'wq-caster.pretty', 'Display_Dock_2x07_P1.27mm.kicad_mod'), 'w').write(f'''(footprint "Display_Dock_2x07_P1.27mm" (version 20221018) (generator wq_caster)
  (layer "F.Cu")
  (descr "Samtec FTSH-107-04-L-D, numbered to match the Waveshare display socket it mates with. Rows are swapped against a stock 2x7 header on purpose.")
  (attr through_hole)
  (fp_text reference "REF**" (at {-P / 2} -2) (layer "F.SilkS") (effects (font (size 0.8 0.8) (thickness 0.12))))
  (fp_text value "Display_Dock" (at {-P / 2} 9.7) (layer "F.Fab") (effects (font (size 0.8 0.8) (thickness 0.12))))
{lines('F.Fab', -2.35, -.635, 1.08, 8.255, .1)}
{lines('F.CrtYd', -2.6, -.89, 1.33, 8.51, .05)}
  (fp_line (start 1.5 -0.5) (end 1.5 0.5) (stroke (width 0.15) (type solid)) (layer "F.SilkS"))
{pads}
)
''')
    print('28 display pins match the label;', ', '.join(f'{n}: {len(v)} pins' for n, v in NETS.items()))
