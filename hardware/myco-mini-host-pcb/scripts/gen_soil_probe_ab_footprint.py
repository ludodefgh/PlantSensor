#!/usr/bin/env python3
"""Generate the A/B comparison soil-probe footprint: comb on F.Cu, wide strips on B.Cu.

One sensing zone per face over the full probe height, no surface/depth
split (dropped 2026-11-29: simpler, and the 2026-11-15 measurements showed the
segment difference was mostly contact, not depth). Purpose: compare the two
electrode geometries in the same pot, same insertion, same moment, each on its
own measurement channel (see docs/pcb-design-decisions.md 2.7 / 2.20 and
issue #26).

  F.Cu : interdigitated comb, 0.75mm fingers / 0.75mm gaps (same geometry as
         SOIL_PROBE_2SEG, so today's measurements stay comparable)
  B.Cu : coplanar strips GND 3 / gap 3 / SENSE 6 / gap 3 / GND 3 mm (same
         cross-section as SOIL_PROBE_2SEG_V2)

Pads reuse the existing 4-pin symbol:
  1 = comb sense   (was SEG1_A -> net P1_07_SOIL_ADC1)
  2 = comb ground  (was SEG1_B -> GND)
  3 = strip sense  (was SEG2_A -> net P1_04_SOIL_ADC2)
  4 = strip ground (was SEG2_B -> GND)

The footprint fits a 20mm-wide blade (user request 2026-11-29, down from
~27mm): 18mm of electrodes plus 1mm per side. ZONE_TOP/ZONE_LEN can shorten
the zone if the wet capacitance turns out too high for the HF reading
(capacitance is proportional to length).

Copper stays under solder mask on both faces (no F.Mask/B.Mask on the pads).
While one face is being measured the firmware should hold the other face's
sense node low, so it acts as a ground screen behind the measured electrode.

This script only writes the library footprint. It does not touch the board.
"""
import os

PROBE_WIDTH = 18.0   # mm, X extent (unchanged)
TOTAL_LEN = 60.0     # mm, footprint outline, same as SOIL_PROBE_2SEG
ZONE_TOP = 0.0       # mm from the top of the footprint to the sensing zone
ZONE_LEN = 60.0      # mm, sensing zone on both faces (full height)

# comb (F.Cu)
SPINE_W = 0.5
FINGER_W = 0.75
FINGER_GAP = 0.75
PITCH = FINGER_W + FINGER_GAP
MARGIN_Y = 0.3
TIP_GAP = 0.4

# strips (B.Cu)
GND_W = 3.0
GAP = 3.0
SENSE_W = PROBE_WIDTH - 2 * GND_W - 2 * GAP

assert ZONE_TOP + ZONE_LEN <= TOTAL_LEN
assert abs(SENSE_W - 2 * GND_W) < 1e-9


def custom_pad(num, anchor, rects, layer):
    ax, ay = anchor
    prims = "\n".join(
        f'        (gr_rect (start {x0-ax:.3f} {y0-ay:.3f}) (end {x1-ax:.3f} {y1-ay:.3f}) (width 0) (fill yes))'
        for x0, y0, x1, y1 in rects)
    return (f'    (pad "{num}" smd custom\n'
            f'        (at {ax:.3f} {ay:.3f})\n'
            f'        (size 0.3 0.3)\n'
            f'        (layers "{layer}")\n'
            f'        (options (clearance outline) (anchor circle))\n'
            f'        (primitives\n{prims}\n        )\n'
            f'    )')


def rect_pad(num, x0, x1, y0, y1, layer):
    return (f'    (pad "{num}" smd rect\n'
            f'        (at {(x0+x1)/2:.3f} {(y0+y1)/2:.3f})\n'
            f'        (size {x1-x0:.3f} {y1-y0:.3f})\n'
            f'        (layers "{layer}")\n'
            f'    )')


y0, y1 = ZONE_TOP, ZONE_TOP + ZONE_LEN

# ---- comb on F.Cu: A spine on the left, B spine on the right ----
finger_len = PROBE_WIDTH - 2 * SPINE_W - TIP_GAP
n_rows = int((ZONE_LEN - 2 * MARGIN_Y) // PITCH)
a_rects = [(0, y0, SPINE_W, y1)]
b_rects = [(PROBE_WIDTH - SPINE_W, y0, PROBE_WIDTH, y1)]
for i in range(n_rows):
    fy0 = y0 + MARGIN_Y + i * PITCH
    fy1 = fy0 + FINGER_W
    if i % 2 == 0:
        a_rects.append((SPINE_W, fy0, SPINE_W + finger_len, fy1))
    else:
        b_rects.append((PROBE_WIDTH - SPINE_W - finger_len, fy0, PROBE_WIDTH - SPINE_W, fy1))

pads = [
    custom_pad("1", (SPINE_W / 2, (y0 + y1) / 2), a_rects, "F.Cu"),
    custom_pad("2", (PROBE_WIDTH - SPINE_W / 2, (y0 + y1) / 2), b_rects, "F.Cu"),
    # ---- strips on B.Cu ----
    rect_pad("4", 0, GND_W, y0, y1, "B.Cu"),
    rect_pad("3", GND_W + GAP, GND_W + GAP + SENSE_W, y0, y1, "B.Cu"),
    rect_pad("4", PROBE_WIDTH - GND_W, PROBE_WIDTH, y0, y1, "B.Cu"),
]

W = PROBE_WIDTH
fp = f'''(footprint "SOIL_PROBE_AB_TEST"
    (version 20250114)
    (generator "myco_host_gen")
    (generator_version "2.1")
    (layer "F.Cu")
    (descr "A/B comparison soil probe, one {ZONE_LEN:g}mm sensing zone per face: F.Cu = interdigitated comb {FINGER_W:g}/{FINGER_GAP:g}mm (pads 1/2), B.Cu = coplanar strips GND {GND_W:g} / gap {GAP:g} / SENSE {SENSE_W:g} / gap {GAP:g} / GND {GND_W:g} mm (pads 3/4). Copper under solder mask. See docs/pcb-design-decisions.md 2.7, 2.20")
    (tags "soil moisture capacitive probe comparison comb strips")
    (property "Reference" "PROBE1"
        (at {W/2:.3f} -3 0)
        (layer "F.SilkS")
        (effects (font (size 1 1) (thickness 0.15)))
    )
    (property "Value" "SOIL_PROBE_AB_TEST"
        (at {W/2:.3f} {TOTAL_LEN+3:.3f} 0)
        (layer "F.Fab")
        (effects (font (size 1 1) (thickness 0.15)))
    )
    (fp_rect (start -0.2 -0.2) (end {W+0.2:.3f} {TOTAL_LEN+0.2:.3f})
        (layer "F.CrtYd") (width 0.05) (fill none))
    (fp_rect (start -0.2 -0.2) (end {W+0.2:.3f} {TOTAL_LEN+0.2:.3f})
        (layer "B.CrtYd") (width 0.05) (fill none))
    (fp_line (start 0 {y0:.3f}) (end {W:.3f} {y0:.3f}) (layer "F.SilkS") (width 0.1))
    (fp_line (start 0 {y1:.3f}) (end {W:.3f} {y1:.3f}) (layer "F.SilkS") (width 0.1))
    (fp_text user "F.Cu: peigne {FINGER_W:g}/{FINGER_GAP:g} - {n_rows} doigts x {finger_len:.1f}mm (pads 1/2)"
        (at {W/2-2:.3f} {(y0+y1)/2:.3f} 90)
        (layer "Cmts.User") (effects (font (size 0.8 0.8) (thickness 0.1))))
    (fp_text user "B.Cu: bandes GND/SENSE/GND (pads 4/3/4)"
        (at {W/2+2:.3f} {(y0+y1)/2:.3f} 90)
        (layer "Cmts.User") (effects (font (size 0.8 0.8) (thickness 0.1))))
{chr(10).join(pads)}
)
'''

out_path = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                        "libs", "myco_host.pretty", "SOIL_PROBE_AB_TEST.kicad_mod")
with open(out_path, "w") as f:
    f.write(fp)

area = lambda rects: sum((x1 - x0) * (yb - ya) for x0, ya, x1, yb in rects)
comb_a, comb_b = area(a_rects), area(b_rects)
strip_s, strip_g = SENSE_W * ZONE_LEN, 2 * GND_W * ZONE_LEN
series = lambda a, b: a * b / (a + b)
print("wrote", out_path)
print(f"zone {ZONE_LEN:g}mm starting {ZONE_TOP:g}mm from the top, {n_rows} comb fingers x {finger_len:.1f}mm")
print(f"comb  : sense {comb_a:.0f} mm2, gnd {comb_b:.0f} mm2, series {series(comb_a, comb_b):.0f} mm2")
print(f"strips: sense {strip_s:.0f} mm2, gnd {strip_g:.0f} mm2, series {series(strip_s, strip_g):.0f} mm2")
