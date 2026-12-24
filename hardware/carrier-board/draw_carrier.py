"""Dimensioned drawing of the carrier board, A4 landscape. Usage: python carrier-board/draw_carrier.py <output.pdf>
Sizes repeat those in build_carrier.py. Rear view: X right (+Y in the 3D model), Y up (+X)."""
import sys
from math import cos, radians, sin
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import Circle, Polygon, Rectangle

P = 1.27
MOUNTS = [(21.5, 0), (0, 21.5), (-21.5, 0), (0, -21.5)]
PINS = [(s * 16.25 + t * P / 2, i * P) for s in (-1, 1) for t in (-1, 1) for i in range(-3, 4)]
GH = [(-6.5, .45, '1'), (6.5, .45, '2'), (-6.5, -6.2, '3'), (6.5, -6.2, '4')]
# Clock parts and pull-ups: center, width, height
SMALL = [(6.5, 9, 6, 4.9), (12.6, 8.8, 1.5, 3.2), (12.6, 11.6, 1, .5), (12.6, 6, 1, .5), (4, 5.3, 1, .5), (8, -12, 1.6, .8), (8, -14, 1.6, .8)]
# Keystone 3000 holder outline, before turning: the cell slides out downwards
HOLDER = [(-9.5, -1.65), (-6.7, -1.65), (-6.7, -4), (-5, -6), (5, -6), (6.7, -4), (6.7, -1.65), (9.5, -1.65), (9.5, 1.65), (6.7, 1.65),
          (6.7, 3.7), (3.8, 6), (-3.8, 6), (-6.7, 3.7), (-6.7, 1.65), (-9.5, 1.65)]
fig = plt.figure(figsize=(297 / 25.4, 210 / 25.4))

def view(x0, y0, scale, half):
    """Axes centered at x0, y0 (page mm) showing +-half mm of board at the given scale."""
    s = half * scale
    ax = fig.add_axes([(x0 - s) / 297, (y0 - s) / 210, 2 * s / 297, 2 * s / 210])
    ax.set_xlim(-half, half); ax.set_ylim(-half, half); ax.axis('off')
    return ax

def board(ax, lw):
    ax.add_patch(Circle((0, 0), 24, fill=False, lw=lw * 1.6))
    for p in MOUNTS: ax.add_patch(Circle(p, 1.6, fill=False, lw=lw))
    for p in PINS: ax.add_patch(Circle(p, .35, fill=False, lw=lw * .7))
    for s in (-1, 1): ax.add_patch(Rectangle((s * 16.25 - 1.715, -4.445), 3.43, 8.89, fill=False, lw=lw * .7, ls='--'))
    for x, y, _ in GH: ax.add_patch(Rectangle((x - 4.12, y - 2.48), 8.24, 4.96, fill=False, lw=lw))
    ax.add_patch(Rectangle((-3.975, -15.05), 7.95, 5, fill=False, lw=lw))
    for x, y, w, h in SMALL: ax.add_patch(Rectangle((x - w / 2, y - h / 2), w, h, fill=False, lw=lw * .7))
    c, s = cos(radians(190)), sin(radians(190))
    ax.add_patch(Polygon([(x * c - y * s - 8.5, x * s + y * c + 12) for x, y in HOLDER], fill=False, lw=lw))
    ax.plot([-26, 26], [0, 0], [0, 0], [-26, 26], color='#999', lw=.3, ls='-.')

A = view(100, 104, 2.6, 36)
board(A, .8)
def dim(p, q, text, off, vertical=False):
    if vertical:
        for y in (p[1], q[1]): A.plot([p[0] if y == p[1] else q[0], off], [y, y], color='#06c', lw=.4)
        A.annotate('', (off, p[1]), (off, q[1]), arrowprops=dict(arrowstyle='<->', color='#06c', lw=.6, shrinkA=0, shrinkB=0))
        A.text(off - .4, (p[1] + q[1]) / 2, text, rotation=90, ha='right', va='center', fontsize=8, color='#06c')
    else:
        for x, y in (p, q): A.plot([x, x], [y, off], color='#06c', lw=.4)
        A.annotate('', (p[0], off), (q[0], off), arrowprops=dict(arrowstyle='<->', color='#06c', lw=.6, shrinkA=0, shrinkB=0))
        A.text((p[0] + q[0]) / 2, off + .3, text, ha='center', va='bottom', fontsize=8, color='#06c')
dim((-24, 0), (24, 0), 'Ø48.00', 32)
dim((-21.5, 0), (21.5, 0), '43.00', 29)
dim((-16.25, 3.81), (16.25, 3.81), '32.50 header centers', 26)
dim((-6.5, -6.2), (6.5, -6.2), '13.00', -29)
dim((-8.5, 12), (0, 12), '8.50', 23)
dim((-16.885, 3.81), (-16.885, -3.81), '7.62', -28, True)
dim((-6.5, .45), (-6.5, -6.2), '6.65', -31, True)
dim((0, 0), (0, -12.55), '12.55', 29, True)
dim((-8.5, 0), (-8.5, 12), '12.00', -34, True)
dim((6.5, .45), (6.5, 9), '8.55', 32, True)
for x, y, n in GH: A.text(x, y + 1.2, f'I2C {n}', ha='center', va='center', fontsize=8)
A.text(-4.6, 14.2, 'CR1220', ha='center', va='center', fontsize=8); A.text(6.5, 10.2, 'CLOCK', ha='center', va='center', fontsize=7)
A.annotate('', (-11.2, 27), (-9.9, 20), arrowprops=dict(arrowstyle='->', color='#555', lw=.8)); A.text(-11.5, 21.3, 'cell out', fontsize=6.5, color='#555', ha='right')
A.text(0, -11.4, 'BATT', ha='center', va='center', fontsize=8)
A.text(-1.9, -17.2, '+', ha='center', fontsize=9); A.text(1.9, -17.2, '−', ha='center', fontsize=9)
A.text(-16.25, 5.2, 'J1', ha='center', fontsize=8); A.text(16.25, 5.2, 'J3', ha='center', fontsize=8)
A.text(9, 14.5, 'SCREEN TOP', ha='center', fontsize=7, color='#555'); A.text(-9, -18, 'USB SIDE', ha='center', fontsize=7, color='#555')
fig.text(.03, .955, 'WQ Caster carrier board, rear view, scale 2.6:1, mm', fontsize=12, weight='bold')

B = view(238, 165, 1, 28)
board(B, .5)
B.plot([-10, 10], [-26, -26], color='k', lw=1); [B.plot([x, x], [-26.8, -25.2], color='k', lw=1) for x in (-10, 10)]
fig.text(238 / 297, .955, 'Scale 1:1, to check on the case', fontsize=10, weight='bold', ha='center')
fig.text(238 / 297, 134.5 / 210, 'Bar is 20 mm. Print at 100 %, print side towards you.', fontsize=7, ha='center')
notes = '''Board: 1.6 mm thick, all parts except J1 and J3 on the rear
4 x Ø3.2 unplated holes on a 43 mm circle
J1, J3: Samtec FTSH-107-04-L-D, 2x7, 1.27 mm pitch,
   body to the display side, holes Ø0.7
I2C 1-4: JST BM04B-GHS-TBT. BATT: JST B2B-PH-SM4-TB
CR1220: Keystone 3000, opening turned 10° left of up

Stack, from the 4-hole cap to the clear cap (mm)
   2.00   M3 spacer
 100.00   2 x M3x50 male-female standoff, 5.5 AF
   1.60   carrier board
   1.65   M3x6 button screw heads (gap to the case)
  12.30   display
   1.45   2 mm silicone foam ring, Ø42 / Ø47, compressed
 119.00   between the cap and flange faces, 150 mm tube
100 mm tube: 1 standoff per corner. 300 mm: 5.

Header pins go 3.07 mm into the display's sockets.
No fasteners go into the display. Not checked on real parts.'''
fig.text(190 / 297, 126 / 210, notes, fontsize=7.6, va='top', family='monospace', linespacing=1.45)
fig.savefig(sys.argv[1])
