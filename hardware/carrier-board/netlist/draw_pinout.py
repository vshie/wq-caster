"""Picture of the carrier board wiring, rear view. Usage: python carrier-board/netlist/draw_pinout.py"""
import os
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import Circle, FancyBboxPatch
from build_netlist import NETS, SCHEMATIC, label, here

COLOR = {'GND': '#222222', 'BAT+': '#c2410c', '+3V3': '#c81e1e', 'SENSOR_SCL': '#15803d', 'SENSOR_SDA': '#1d4ed8'}
NAME = {'GND': 'GND', 'BAT+': 'BAT +', '+3V3': '3.3 V', 'SENSOR_SCL': 'SCL', 'SENSOR_SDA': 'SDA'}
of = {p: net for net, nodes in NETS.items() for p in nodes}
fig, ax = plt.subplots(figsize=(11, 7.6)); ax.set_xlim(0, 110); ax.set_ylim(0, 76); ax.axis('off')
ax.text(2, 72.5, 'Carrier board wiring, seen from the rear with USB-C at the bottom', fontsize=15, weight='bold')
ax.text(2, 69, 'Grey pins are not connected. Pin numbers match the display. Text beside each pin is what the unit\'s label says.', fontsize=10, color='#444')

for ref, cx, title in (('J1', 17, 'J1, left header'), ('J3', 93, 'J3, right header')):
    ax.add_patch(FancyBboxPatch((cx - 5, 15), 10, 45, boxstyle='round,pad=0.6', fc='#f3f3f3', ec='#888'))
    ax.text(cx, 63.3, title, ha='center', fontsize=12, weight='bold')
    for n in range(1, 15):
        row, k, text = label(ref, n)
        left = (row == 'outer') == (ref == 'J1')
        x, y = cx + (-2.7 if left else 2.7), 57 - k * 6.5
        net = of.get((ref, str(n)))
        ax.add_patch(Circle((x, y), 2.2, fc=COLOR.get(net, '#c9c9c9'), ec='none'))
        ax.text(x, y, str(n), ha='center', va='center', color='white' if net else '#555', fontsize=9, weight='bold')
        ax.text(cx + (-7 if left else 7), y, text, ha='right' if left else 'left', va='center', fontsize=10,
                color=COLOR.get(net, '#999'), weight='bold' if net else 'normal')

ax.text(55, 63.3, 'J4 to J7, four JST-GH sensor plugs', ha='center', fontsize=12, weight='bold')
def plug(ref, y, x0, step, what):
    for i, w in enumerate(what):
        net = of[(ref, str(i + 1))]
        ax.add_patch(Circle((x0 + i * step, y), 2.2, fc=COLOR[net], ec='none'))
        ax.text(x0 + i * step, y, str(i + 1), ha='center', va='center', color='white', fontsize=9, weight='bold')
        ax.text(x0 + i * step, y - 4.3, NAME[net], ha='center', fontsize=10, color=COLOR[net], weight='bold')
        ax.text(x0 + i * step, y - 7, w, ha='center', fontsize=8.5, color='#444')
plug('J4', 56, 41.5, 9, ['red wire', 'green wire', 'white wire', 'black wire'])
ax.text(55, 45, 'All four are wired the same. Wire colors are Blue Robotics\'.', ha='center', fontsize=9, color='#444')
ax.text(55, 37.5, 'J2, battery', ha='center', fontsize=12, weight='bold')
plug('J2', 31.5, 50.5, 9, ['', ''])
ax.text(55, 21.5, 'R1, R2: 4.7 kΩ from SCL and SDA to 3.3 V', ha='center', fontsize=10)
ax.text(55, 17.8, 'U1: MCP7940N clock on SCL and SDA, address 0x6F', ha='center', fontsize=10)
ax.text(55, 13.5, 'SCL is GPIO43, marked TX on the unit. SDA is GPIO44, marked RX.', ha='center', fontsize=10, weight='bold')
ax.text(55, 10.5, 'The unit\'s own SCL and SDA pins (GPIO48 and 47) are shared with its\ntouch, motion and clock chips, so the sensors do not use them.', ha='center', va='top', fontsize=9, color='#444')
fig.savefig(os.path.join(here, 'pinout.png'), dpi=150, bbox_inches='tight')
