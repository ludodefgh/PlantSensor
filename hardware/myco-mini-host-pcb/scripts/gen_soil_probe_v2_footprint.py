#!/usr/bin/env python3
"""Generate the V2 soil-probe footprint: 2 segments, wide coplanar strips, both faces.

Replaces the interdigitated comb of SOIL_PROBE_2SEG (0.75/0.75mm, ~1mm field
penetration). Measurements on the v1.0.0 board (2026-11-15) showed the comb
reads mostly the layer of soil touching the board: moving the probe and
tamping the soil shifted the deep segment by ~47% at constant moisture.

Layout of one segment, seen across the 18mm blade width, identical on F.Cu
and B.Cu:

      | GND |  gap  |   SENSE   |  gap  | GND |
      |  3  |   3   |     6     |   3   |  3  |     (mm)

- Electrode period ~15mm instead of 3mm -> field reaches ~5mm into the soil
  (same lambda/3 rule as decision log 2.7), averaging over a much larger
  volume than a soil grain.
- SENSE in the middle, GND outside: the grounded strips screen the high-Z
  node from the pot wall and from a hand.
- SENSE area = GND area (6 = 2x3): in moist soil the probe behaves as the two
  solder-mask capacitances in series through the soil, which is maximised
  when both electrode areas are equal.
- Same pattern on both faces doubles the sensed area; same-potential copper
  front/back also removes the through-board FR4 capacitance from the baseline.
- No F.Mask/B.Mask on the pads: copper stays under solder mask (bare copper
  would let the soil shunt the 220k RC node and corrode).

Pad numbers match the existing symbol (1=SEG1 sense, 2=SEG1 GND, 3=SEG2
sense, 4=SEG2 GND), so it is a drop-in footprint swap. Same-numbered pads on
the two faces / two sides still have to be joined by the layout (vias above
the soil line where possible, plugged+capped otherwise - decision log 2.19).

On B.Cu the left GND strip of SEG1 is split by a FEED_CHANNEL: a slot meant
for the SEG2 sense trace, so that it runs flanked by ground instead of in
front of SEG1's soil. It then crosses to the centre in the SEG_GAP.

This script only writes the library footprint. It does not touch the board.
"""
import os

PROBE_WIDTH = 18.0   # mm, X extent (unchanged from SOIL_PROBE_2SEG)
GND_W = 3.0          # mm, each outer ground strip
GAP = 3.0            # mm, between a ground strip and the sense strip
SENSE_W = PROBE_WIDTH - 2 * GND_W - 2 * GAP   # 6.0 mm
SEG_HEIGHT = 29.0    # mm, Y extent of one segment (unchanged)
SEG_GAP = 2.0        # mm, between segment 1 and segment 2 (unchanged)
FEED_CHANNEL = 0.8   # mm, slot in SEG1's left B.Cu ground strip (0.2 trace + 2x0.3)

assert abs(SENSE_W - 2 * GND_W) < 1e-9, "keep sense area equal to total ground area"


def rect_pad(num, x0, x1, y0, y1, layer):
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    return (f'    (pad "{num}" smd rect\n'
            f'        (at {cx:.3f} {cy:.3f})\n'
            f'        (size {x1 - x0:.3f} {y1 - y0:.3f})\n'
            f'        (layers "{layer}")\n'
            f'    )')


def segment_pads(sense_num, gnd_num, y_top, layer, feed_channel=False):
    y0, y1 = y_top, y_top + SEG_HEIGHT
    pads = []
    if feed_channel:
        half = (GND_W - FEED_CHANNEL) / 2
        pads.append(rect_pad(gnd_num, 0, half, y0, y1, layer))
        pads.append(rect_pad(gnd_num, GND_W - half, GND_W, y0, y1, layer))
    else:
        pads.append(rect_pad(gnd_num, 0, GND_W, y0, y1, layer))
    pads.append(rect_pad(sense_num, GND_W + GAP, GND_W + GAP + SENSE_W, y0, y1, layer))
    pads.append(rect_pad(gnd_num, PROBE_WIDTH - GND_W, PROBE_WIDTH, y0, y1, layer))
    return pads


seg1_top = 0.0
seg2_top = SEG_HEIGHT + SEG_GAP
total_len = 2 * SEG_HEIGHT + SEG_GAP

pads = []
pads += segment_pads("1", "2", seg1_top, "F.Cu")
pads += segment_pads("3", "4", seg2_top, "F.Cu")
pads += segment_pads("1", "2", seg1_top, "B.Cu", feed_channel=True)
pads += segment_pads("3", "4", seg2_top, "B.Cu")

W = PROBE_WIDTH
fp = f'''(footprint "SOIL_PROBE_2SEG_V2"
    (version 20250114)
    (generator "myco_host_gen")
    (generator_version "2.0")
    (layer "F.Cu")
    (descr "2-segment capacitive soil moisture probe V2: wide coplanar strips GND {GND_W:g} / gap {GAP:g} / SENSE {SENSE_W:g} / gap {GAP:g} / GND {GND_W:g} mm, same pattern on F.Cu and B.Cu, copper under solder mask. Replaces the 0.75mm comb (field depth ~1mm) for ~5mm field depth. See docs/pcb-design-decisions.md")
    (tags "soil moisture capacitive probe coplanar strips")
    (property "Reference" "PROBE1"
        (at {W/2:.3f} -3 0)
        (layer "F.SilkS")
        (effects (font (size 1 1) (thickness 0.15)))
    )
    (property "Value" "SOIL_PROBE_2SEG_V2"
        (at {W/2:.3f} {total_len+3:.3f} 0)
        (layer "F.Fab")
        (effects (font (size 1 1) (thickness 0.15)))
    )
    (fp_rect (start -0.2 -0.2) (end {W+0.2:.3f} {total_len+0.2:.3f})
        (layer "F.CrtYd") (width 0.05) (fill none))
    (fp_rect (start -0.2 -0.2) (end {W+0.2:.3f} {total_len+0.2:.3f})
        (layer "B.CrtYd") (width 0.05) (fill none))
    (fp_line (start 0 {seg1_top:.3f}) (end {W:.3f} {seg1_top:.3f}) (layer "F.SilkS") (width 0.1))
    (fp_line (start 0 {seg1_top+SEG_HEIGHT:.3f}) (end {W:.3f} {seg1_top+SEG_HEIGHT:.3f}) (layer "F.SilkS") (width 0.1))
    (fp_line (start 0 {seg2_top:.3f}) (end {W:.3f} {seg2_top:.3f}) (layer "F.SilkS") (width 0.1))
    (fp_line (start 0 {seg2_top+SEG_HEIGHT:.3f}) (end {W:.3f} {seg2_top+SEG_HEIGHT:.3f}) (layer "F.SilkS") (width 0.1))
    (fp_text user "SEG1 (surface) - GND/SENSE/GND, F+B"
        (at {W/2:.3f} {seg1_top+SEG_HEIGHT/2:.3f} 90)
        (layer "Cmts.User") (effects (font (size 0.8 0.8) (thickness 0.1))))
    (fp_text user "SEG2 (profondeur) - GND/SENSE/GND, F+B"
        (at {W/2:.3f} {seg2_top+SEG_HEIGHT/2:.3f} 90)
        (layer "Cmts.User") (effects (font (size 0.8 0.8) (thickness 0.1))))
    (fp_text user "B.Cu: canal piste SENSE SEG2"
        (at {GND_W/2:.3f} {seg1_top+SEG_HEIGHT/2:.3f} 90)
        (layer "Cmts.User") (effects (font (size 0.5 0.5) (thickness 0.08))))
{chr(10).join(pads)}
)
'''

out_path = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                        "libs", "myco_host.pretty", "SOIL_PROBE_2SEG_V2.kicad_mod")
with open(out_path, "w") as f:
    f.write(fp)

sense_area = SENSE_W * SEG_HEIGHT
print("wrote", out_path)
print(f"per segment and per face: SENSE {sense_area:.0f} mm2, GND {2*GND_W*SEG_HEIGHT:.0f} mm2 "
      f"(B.Cu SEG1 GND: {(2*GND_W-FEED_CHANNEL)*SEG_HEIGHT:.0f} mm2 with the feed channel)")
print(f"total {PROBE_WIDTH:g} x {total_len:g} mm, {len(pads)} pads")
