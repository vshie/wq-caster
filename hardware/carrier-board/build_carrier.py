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
FRONT = -0.05                       # clears the case's label
REAR = FRONT - THICK
HEADER_Y, PITCH = 16.25, 1.27       # female headers in the case
CASE_SCREWS = [(x, y) for x in (-11.55, 11.55) for y in (-15.75, 15.75)]     # 2.4 mm holes
TUBE_MOUNTS = [(21.5, 0), (0, 21.5), (-21.5, 0), (0, -21.5)]                 # 3.2 mm holes, 43 mm circle

# Rear view: u is to the right (+Y), v is up (+X), as in Waveshare's pinout picture.
rear = Plane(origin=(0, 0, REAR), xDir=(0, 1, 0), normal=(0, 0, -1))
CONNECTORS = [('1', -6.5, 5.6), ('2', 6.5, 5.6), ('3', -6.5, -5.6), ('4', 6.5, -5.6)]
BATTERY = (0, -14.6)                # u, v; surface mount, because tails would touch the metal case

pins = [(x * PITCH, s * HEADER_Y + t * PITCH / 2) for x in range(-3, 4) for s in (-1, 1) for t in (-1, 1)]
board = (W('XY', origin=(0, 0, REAR)).circle(DIA / 2).extrude(THICK)
         .cut(W('XY', origin=(0, 0, REAR)).pushPoints(CASE_SCREWS).circle(1.2).extrude(THICK))
         .cut(W('XY', origin=(0, 0, REAR)).pushPoints(TUBE_MOUNTS).circle(1.6).extrude(THICK))
         .cut(W('XY', origin=(0, 0, REAR)).pushPoints(pins).circle(.35).extrude(THICK)))

header = load(here, 'kicad-models', 'PinHeader_2x07_P1.27mm_Vertical.step')
b = header.BoundingBox()            # KiCad: seated on Z=0, long side on Y
header = header.translate(V(-(b.xmin + b.xmax) / 2, -(b.ymin + b.ymax) / 2, 0)).rotate(V(), V(0, 0, 1), 90)
headers = {n: header.translate(V(0, s * HEADER_Y, FRONT)) for n, s in (('J1', -1), ('J3', 1))}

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
ring = lambda pts, ro, ri: W('XY', origin=(0, 0, REAR - .03)).pushPoints(pts).circle(ro).circle(ri).extrude(.03)
copper = pads.union(ring(CASE_SCREWS, 1.9, 1.2)).union(ring(TUBE_MOUNTS, 2.4, 1.6))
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
for n, h in headers.items(): A.add(h, name=f'{n}_male_2x7_1.27mm', color=C(.12, .12, .13))
for n, c in connectors.items(): A.add(c, name=f'I2C_{n}_JST_BM04B-GHS-TBT', color=C(.93, .90, .80))
A.add(battery, name='battery_JST_B2B-PH-SM4-TB_simplified', color=C(.93, .90, .80))
path = os.path.join(sys.argv[1], 'carrier-board.step')
A.export(path, write_pcurves=False)

# Clash check against the case and Waveshare's headers
D = cq.Assembly.importStep(os.path.join(case, 'waveshare-1.43-B-case.step'))
mine = {'pcb': board.val(), **headers}
for sh, name, loc, _ in D:
    n = name.split('/')[-1]
    if n.startswith(('rear_plate', 'header', 'case_body', 'label')):
        other = sh.moved(loc)
        for m, s in mine.items():
            print(f'{m} / {n}: {s.intersect(other).Volume():.3f} mm3')
b = headers['J3'].BoundingBox()
print(f'pin tips at Z {b.zmax:.2f}, {b.zmax - 1.6:.2f} mm into the sockets')
print(path, round(os.path.getsize(path) / 1e6, 2), 'MB')
