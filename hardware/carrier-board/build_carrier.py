"""Carrier board that plugs onto the back of the cased Waveshare display. Units mm.
Same axes as case-model: Z=0 is the case's rear face, +Z towards the screen, USB-C on -X, buttons on +Y.
Usage, from hardware/: python carrier-board/build_carrier.py <output dir>"""
import os, sys
import cadquery as cq
from cadquery import Location as L, Plane, Vector as V, Workplane as W

here = os.path.dirname(os.path.abspath(__file__))
case = os.path.join(here, '..', 'case-model')
load = lambda *p: cq.importers.importStep(os.path.join(*p)).val()

DIA, THICK = 48.0, 1.6
FRONT = -1.65                       # M3 button heads (ISO 7380, 1.65 mm high) sit between board and case
REAR = FRONT - THICK
HEADER_Y, PITCH = 16.25, 1.27       # female headers in the case
TUBE_MOUNTS = [(21.5, 0), (0, 21.5), (-21.5, 0), (0, -21.5)]                 # 3.2 mm unplated holes, 43 mm circle

# Rear view: u is to the right (+Y), v is up (+X), as in Waveshare's pinout picture.
rear = Plane(origin=(0, 0, REAR), xDir=(0, 1, 0), normal=(0, 0, -1))
CONNECTORS = [('1', -6.5, 5.6), ('2', 6.5, 5.6), ('3', -6.5, -5.6), ('4', 6.5, -5.6)]
BATTERY = (0, -14.6)                # u, v; surface mount, so the front stays bare

pins = [(x * PITCH, s * HEADER_Y + t * PITCH / 2) for x in range(-3, 4) for s in (-1, 1) for t in (-1, 1)]
board = (W('XY', origin=(0, 0, REAR)).circle(DIA / 2).extrude(THICK)
         .cut(W('XY', origin=(0, 0, REAR)).pushPoints(TUBE_MOUNTS).circle(1.6).extrude(THICK))
         .cut(W('XY', origin=(0, 0, REAR)).pushPoints(pins).circle(.35).extrude(THICK)))

# Samtec FTSH-107-04-L-D: 2.51 mm body, 3.81 mm posts, 2.29 mm tails, 0.41 mm square pins
BODY, POST, TAIL = 2.51, 3.81, 2.29
def header(side):
    at = [p for p in pins if p[1] * side > 0]
    body = W('XY', origin=(0, side * HEADER_Y, FRONT)).rect(7 * PITCH, 3.43).extrude(BODY)
    return body.union(W('XY', origin=(0, 0, FRONT - TAIL)).pushPoints(at).rect(.41, .41).extrude(TAIL + BODY + POST)).val()
headers = {'J1': header(-1), 'J3': header(1)}
SCREW_HEAD = (2.85, 1.65)           # ISO 7380 M3 button head: radius, height
screws = (W('XY', origin=(0, 0, FRONT)).pushPoints(TUBE_MOUNTS).circle(SCREW_HEAD[0]).extrude(SCREW_HEAD[1])
          .union(W('XY', origin=(0, 0, FRONT - 6)).pushPoints(TUBE_MOUNTS).circle(1.5).extrude(6)))

gh = load(here, 'kicad-models', 'JST_GH_BM04B-GHS-TBT_1x04-1MP_P1.25mm_Vertical.step')
place = lambda u, v: rear.location * L(V(u, v, 0))
connectors = {n: gh.moved(place(u, v)) for n, u, v in CONNECTORS}
pads = W(rear)
for _, u, v in CONNECTORS:
    pads = pads.pushPoints([(u + x, v - 1.95) for x in (-1.875, -.625, .625, 1.875)]).rect(.6, 1.7).extrude(.03, combine=True)
    pads = pads.union(W(rear).pushPoints([(u + x, v + 1.4) for x in (-3.725, 3.725)]).rect(1, 2.8).extrude(.03))
u, v = BATTERY
pads = pads.union(W(rear).pushPoints([(u - 1, v - .5), (u + 1, v - .5)]).rect(1, 5.5).extrude(.03))
pads = pads.union(W(rear).pushPoints([(u - 3.4, v + 1.75), (u + 3.4, v + 1.75)]).rect(1.6, 3).extrude(.03))
# Simplified JST B2B-PH-SM4-TB: outline from KiCad's footprint, height estimated
battery = (W(rear).center(u, v + 1.75).rect(7.95, 5).extrude(6)
           .cut(W(rear).workplane(offset=1.5).center(u, v + 1.75).rect(5.9, 3.6).extrude(4.5))
           .union(W(rear).pushPoints([(u - 1, v + 1.75), (u + 1, v + 1.75)]).rect(.5, .5).extrude(5)))
pullups = W(rear).pushPoints([(-1.6, 0), (1.6, 0)]).rect(1.6, .8).extrude(.45)
copper = pads
silk = None
label = lambda t, u, v, s: W(rear).center(u, v).text(t, s, .02, combine=False)
for t, u, v, s in [*[(f'I2C {n}', u, v + (4 if v > 0 else -4.4), 1.5) for n, u, v in CONNECTORS],
                   *[('1', u - 3.1, v - 3.2, 1.3) for n, u, v in CONNECTORS],
                   ('4k7', -1.6, 1.0, .9), ('4k7', 1.6, 1.0, .9), ('USB', -8, -14, 1.8), ('BATT', 8, -14, 1.8),
                   ('+', u - 2.8, v - 2.4, 1.8), ('-', u + 2.8, v - 2.4, 1.8), ('SCREEN TOP', 0, 15, 1.8)]:
    silk = label(t, u, v, s) if silk is None else silk.add(label(t, u, v, s))
silk = cq.Compound.makeCompound([s for x in silk.vals() for s in x.Solids()])

A = cq.Assembly(name='wq-caster-carrier-board')
C = cq.Color
A.add(board, name='pcb', color=C(.05, .30, .16))
A.add(copper, name='pads', color=C(.85, .68, .25))
A.add(silk, name='silkscreen', color=C(.95, .95, .95))
A.add(pullups, name='pullups_4k7', color=C(.1, .1, .1))
for n, h in headers.items(): A.add(h, name=f'{n}_FTSH-107-04-L-D', color=C(.12, .12, .13))
for n, c in connectors.items(): A.add(c, name=f'I2C_{n}_JST_BM04B-GHS-TBT', color=C(.93, .90, .80))
A.add(screws, name='screws_M3x6_button_head', color=C(.7, .7, .72))
A.add(battery, name='battery_JST_B2B-PH-SM4-TB_simplified', color=C(.93, .90, .80))
path = os.path.join(sys.argv[1], 'carrier-board.step')
A.export(path, write_pcurves=False)

# Clash check against the case and Waveshare's headers
D = cq.Assembly.importStep(os.path.join(case, 'waveshare-1.43-B-case.step'))
mine = {'pcb': board.val(), 'screws': screws.val(), **headers}
for sh, name, loc, _ in D:
    n = name.split('/')[-1]
    if n.startswith(('rear_plate', 'header', 'case_body', 'label')):
        other = sh.moved(loc)
        for m, s in mine.items():
            print(f'{m} / {n}: {s.intersect(other).Volume():.3f} mm3')
b = headers['J3'].BoundingBox()
print(f'pin tips at Z {b.zmax:.2f}, {b.zmax - 1.6:.2f} mm into the sockets')
print(path, round(os.path.getsize(path) / 1e6, 2), 'MB')

# Board outline and holes for the PCB layout, seen from the rear: X right, Y up
flat = lambda pts: [(y, x) for x, y in pts]
dxf = cq.exporters.DxfDocument()
for layer, pts, rad in (('Edge.Cuts', [(0, 0)], DIA / 2), ('NPTH_3.2', TUBE_MOUNTS, 1.6), ('PTH_0.7', pins, .35)):
    dxf.add_layer(layer)
    dxf.add_shape(W('XY').pushPoints(flat(pts)).circle(rad), layer)
dxf.document.saveas(os.path.join(sys.argv[1], 'carrier-board.dxf'))
