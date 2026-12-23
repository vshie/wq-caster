"""Cased Waveshare display and carrier board in a Blue Robotics 2" enclosure. Units mm.
Axes: Z is the tube axis, Z=0 is the tube's rear end, +Z towards the clear end cap.
Usage, from hardware/: python enclosure/build_enclosure.py <output dir> [--tube 106277-150] [--display fits|as-asked]"""
import argparse, math, os
import cadquery as cq
from cadquery import Location as L, Vector as V

ap = argparse.ArgumentParser()
ap.add_argument('out')
ap.add_argument('--tube', default='106277-150',
                choices=['106277-100', '106277-150', '106277-300', '100230-101', '100230-151', '100230-301'],
                help='106277 is aluminum, 100230 is acrylic; the last part is the length')
ap.add_argument('--display', default='fits', choices=['fits', 'as-asked'],
                help='fits: just behind the flange. as-asked: against the acrylic, which overlaps the flange')
a = ap.parse_args()

here = os.path.dirname(os.path.abspath(__file__))
br = os.path.join(here, '..', 'blue-robotics')
case = os.path.join(here, '..', 'case-model')
load = lambda *p: cq.importers.importStep(os.path.join(*p)).val()

PISTON, FLANGE = 15.5, 21.5   # flange depth inside the tube, overall flange length
DISPLAY = 12.3                # display thickness
GAP = 0.5                     # space left between the display glass and the metal flange

tube = load(br, f'BR-{a.tube}_RevB.STEP')
LEN = tube.BoundingBox().xlen
# tube file: axis along X from -LEN to 0, key notch on -Z. Turn it so the notch faces +Y.
tube = tube.rotate(V(), V(0, 1, 0), -90).rotate(V(), V(0, 0, 1), 90)
b = tube.BoundingBox()
tube = tube.translate(V(0, 0, -b.zmin))
z_flange = LEN - PISTON
flange = load(br, 'BR-102922-998_RevB.step').translate(V(0, 0, z_flange))
z_acrylic = z_flange + FLANGE
# the acrylic cap's screw holes start at 0 deg, the flange's at 30 deg
window = load(br, 'WTE2-P-END-CAP-R2.STEP').rotate(V(), V(0, 0, 1), 30).translate(V(0, 0, z_acrylic))
rear = load(br, 'BR-102922-004_RevB.step').rotate(V(), V(0, 1, 0), 180).translate(V(0, 0, PISTON))
z_front = z_acrylic if a.display == 'as-asked' else z_flange - GAP
# turned 45 deg so the carrier board's tube mounts line up with the rear cap's M3 holes
display_loc = L(V(0, 0, z_front - DISPLAY), V(0, 0, 1), 45)
carrier = load(here, '..', 'carrier-board', 'carrier-board.step').moved(display_loc)
envelope = load(case, 'waveshare-1.43-B-envelope.step').moved(display_loc)

parts = {'tube': tube, 'flange': flange, 'clear_end_cap': window, 'rear_cap_4xM10': rear, 'display': envelope, 'carrier': carrier}
names = list(parts)
for i, m in enumerate(names):
    for n in names[i + 1:]:
        p, q = parts[m].BoundingBox(), parts[n].BoundingBox()
        if (m, n) == ('display', 'carrier'):
            continue    # the envelope has no header openings; build_carrier.py checks this pair
        if p.zmax > q.zmin and q.zmax > p.zmin:
            print(f'overlap {m} / {n}: {parts[m].intersect(parts[n]).Volume():.2f} mm3')
print(f'tube length {LEN:.1f}, display glass to acrylic {z_acrylic - z_front:.1f}, '
      f'free length behind carrier board {carrier.BoundingBox().zmin - PISTON:.1f}, '
      f'overall length {z_acrylic + 6.35 + FLANGE - PISTON:.2f}')
r = max(math.hypot(v.X, v.Y) for v in envelope.Vertices())
print(f'display reaches radius {r:.2f}')

grey, clear = cq.Color(.30, .32, .35), cq.Color(.75, .88, .95, .3)
asm = cq.Assembly(name='wq-caster-2in-enclosure')
asm.add(tube, name=f'tube_BR-{a.tube}', color=clear if a.tube.startswith('100230') else grey)
asm.add(flange, name='flange_BR-100276-998', color=cq.Color(.15, .16, .18))
asm.add(window, name='clear_end_cap_BR-100094', color=clear)
asm.add(rear, name='rear_cap_4xM10_BR-100276-004', color=cq.Color(.15, .16, .18))
display = cq.Assembly.importStep(os.path.join(case, 'waveshare-1.43-B-case.step'))
asm.add(display, name='display_waveshare_1.43-B', loc=display_loc)
board = cq.Assembly.importStep(os.path.join(here, '..', 'carrier-board', 'carrier-board.step'))
asm.add(board, name='carrier_board', loc=display_loc)
suffix = '' if a.display == 'fits' else '-display-as-asked'
path = os.path.join(a.out, f'wq-caster-2in-enclosure-{a.tube}{suffix}.step')
asm.export(path, write_pcurves=False)
print(path, round(os.path.getsize(path) / 1e6, 1), 'MB')
