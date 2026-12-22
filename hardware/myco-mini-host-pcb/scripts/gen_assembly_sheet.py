#!/usr/bin/env python3
"""Generate the printable Letter assembly sheet (map + checklist) of the host PCB.

Read-only on the board: it loads the .kicad_pcb and the BOM, never saves them.
Usage: python3 scripts/gen_assembly_sheet.py   (from hardware/myco-mini-host-pcb)
Output: ../../docs/host-pcb-assembly-sheet.pdf (needs google-chrome)
"""
import csv, html, math, re, subprocess, sys, tempfile
from pathlib import Path
import pcbnew

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT.parent.parent / "docs" / "host-pcb-assembly-sheet.pdf"
board = pcbnew.LoadBoard(str(ROOT / "myco-mini-host-pcb.kicad_pcb"))
mm = pcbnew.ToMM

SCALE = 3.6                          # map magnification
X0, Y0, X1, Y1 = 50.4, 20.0, 105.1, 83.6   # board area shown, KiCad mm
PIN1 = {"U1", "U2", "U3", "U4", "Q1", "Q3", "Q4", "D1", "D2", "D3", "SW1"}
PKG = {"C_0805": "0805", "_0603": "0603", "L_1008": "1008", "SOT-23-5": "SOT-23-5", "SOT-25-5": "SOT-25-5",
       "SOT-23_": "SOT-23", "SOD-123": "SOD-123", "DFN-4": "DFN-4", "WSOF-6": "WSOF-6",
       "5050": "5050-6P", "SW-SMD_8P": "DIP 4", "SW-SMD_4P": "Tact 4P"}
NOTES = {"U1": "Pin 1", "U2": "Pin 1, peu de pâte au centre", "U3": "Pin 1, peu de pâte au centre",
         "U4": "Pin 1", "Q1": "Pin 1", "D1": "Pin 1 en haut à droite",
         "D2": "Cathode : D2 à gauche, D3 à droite", "SW1": "Repère position 1"}

# --- BOM -------------------------------------------------------------------
lcsc, rows = {}, []
for r in csv.DictReader(open(ROOT / "bom_jlcpcb.csv", encoding="utf-8")):
    m = re.match(r"C\d+", r["LCSC Part #"])
    refs = r["Designator"].split(",")
    if not m:
        continue
    pkg = next((v for k, v in PKG.items() if k in r["Footprint"]), "")
    rows.append((m[0], r["Comment"], pkg, refs))
    for ref in refs:
        lcsc[ref] = m[0]

# Cross-check against the LCSC texts drawn on User.2
texts = [(d.GetText(), mm(d.GetPosition().x), mm(d.GetPosition().y)) for d in board.GetDrawings()
         if d.GetLayer() == pcbnew.User_2 and hasattr(d, "GetText")]
smd = {}
for f in board.GetFootprints():
    ref = f.GetReference()
    if any(p.IsOnLayer(pcbnew.F_Paste) for p in f.Pads()):
        smd[ref] = f
        x, y = mm(f.GetPosition().x), mm(f.GetPosition().y)
        # U2's text sits beside its tiny footprint, hence the 4 mm radius
        if not any(t[0] == lcsc.get(ref) and math.hypot(t[1] - x, t[2] - y) < 4 for t in texts):
            sys.exit(f"LCSC mismatch on {ref}: BOM {lcsc.get(ref)} not found on User.2 nearby")
if sorted(t[0] for t in texts) != sorted([lcsc[r] for r in smd] + [lcsc["BT1"]]):
    sys.exit("BOM and User.2 do not list the same LCSC numbers")

# --- Map -------------------------------------------------------------------
px = lambda x: (x - X0) * SCALE
py = lambda y: (y - Y0) * SCALE
def path(ps):
    d = ""
    for i in range(ps.OutlineCount()):
        o = ps.Outline(i)
        d += "M" + "L".join(f"{px(mm(o.CPoint(k).x)):.2f} {py(mm(o.CPoint(k).y)):.2f}"
                            for k in range(o.PointCount())) + "Z"
    return d

W, H = (X1 - X0) * SCALE, (Y1 - Y0) * SCALE
s = []
for d in board.GetDrawings():
    if d.GetLayer() != pcbnew.Edge_Cuts:
        continue
    if d.GetShapeStr() == "Circle":
        s.append(f'<circle class="edge" cx="{px(mm(d.GetCenter().x)):.2f}" cy="{py(mm(d.GetCenter().y)):.2f}" r="{mm(d.GetRadius())*SCALE:.2f}"/>')
    else:
        s.append(f'<path class="edge" d="{path(d.GetPolyShape())}"/>')
labels = []
for f in board.GetFootprints():
    ref = f.GetReference()
    if ref in ("J1", "J2"):
        for p in f.Pads():
            q = p.GetPosition()
            s.append(f'<circle class="tht" cx="{px(mm(q.x)):.2f}" cy="{py(mm(q.y)):.2f}" r="{0.75*SCALE:.2f}"/>')
        q = f.GetPosition()
        labels.append(f'<text class="grey" transform="translate({px(mm(q.x)-(2.0 if ref=="J1" else -2.0)):.1f} {py(46.4):.1f}) rotate(-90)">{ref} (au fer)</text>')
    if ref not in smd:
        continue
    for p in f.Pads():
        cls = "pad"
        if ref in PIN1 and p.GetNumber() == "1":
            cls = "pad1"
        s.append(f'<path class="{cls}" d="{path(p.GetEffectivePolygon(pcbnew.F_Cu))}"/>')
    c = f.GetCourtyard(pcbnew.F_CrtYd).BBox()
    x, y, w, h = (mm(v) for v in (c.GetX(), c.GetY(), c.GetWidth(), c.GetHeight()))
    s.append(f'<rect class="body" x="{px(x):.2f}" y="{py(y):.2f}" width="{w*SCALE:.2f}" height="{h*SCALE:.2f}" rx="0.6"/>')
    cx, cy, rot, code = px(x + w / 2), py(y + h / 2), 0, lcsc[ref]
    avail = w * SCALE
    if ref == "U2":           # too small for its label: put it on the right
        cx, avail = px(x + w) + 9.5, 17
        cy = py(25.3)
    elif h > w * 1.3 and ref not in ("SW1", "SW2"):
        rot, avail = -90, h * SCALE
    size = min(2.75, avail * 0.94 / (len(code) * 0.6))
    if ref in ("SW1", "SW2", "D1"):
        size = 3.2
    labels.append(f'<g transform="translate({cx:.2f} {cy:.2f}) rotate({rot})">'
                  f'<text class="ref" y="-0.35" font-size="{size:.2f}">{ref}</text>'
                  f'<text class="code" y="{size*0.86:.2f}" font-size="{size:.2f}">{code}</text></g>')
svg = (f'<svg width="{W:.1f}mm" height="{H:.1f}mm" viewBox="0 0 {W:.2f} {H:.2f}">'
       # black hatching for pin 1, readable on a monochrome printer
       '<defs><pattern id="hatch" width="0.8" height="0.8" patternUnits="userSpaceOnUse" patternTransform="rotate(45)">'
       '<rect width="0.8" height="0.8" fill="#fff"/><rect width="0.36" height="0.8" fill="#000"/></pattern></defs>' + "".join(s) + "".join(labels) + "</svg>")

# --- Checklist ---------------------------------------------------------------
key = lambda r: (r[3][0].rstrip("0123456789"), int(re.search(r"\d+", r[3][0])[0]))
body = ""
nparts = 0
for code, val, pkg, refs in sorted((r for r in rows if r[3][0] in smd), key=key):
    nparts += len(refs)
    note = next((NOTES[r] for r in refs if r in NOTES), "Pin 1" if refs[0] in PIN1 else "")
    boxes = "".join(f'<span class="bx"><i></i>{r}</span>' for r in refs)
    body += (f"<tr><td class=c>{code}</td><td style=\"white-space:nowrap\">{html.escape(val)}</td><td>{pkg}</td>"
             f"<td class=n>{len(refs)}</td><td>{boxes}</td><td>{note}</td></tr>")
assert nparts == len(smd), (nparts, len(smd))

page = f"""<!DOCTYPE html><html lang="fr"><meta charset="utf-8"><title>Myco Host v1.1 - feuille d'assemblage</title><style>
@page {{ size: 8.5in 11in; margin: 0 }}
* {{ box-sizing: border-box }} body {{ margin: 0; font-family: "DejaVu Sans", Arial, sans-serif; color: #000 }}
.p {{ width: 215.9mm; height: 279.2mm; padding: 9mm 9.5mm 8mm; overflow: hidden; break-after: page }} .p:last-child {{ break-after: auto }}
h1 {{ font-size: 13pt; margin: 0 0 1mm }} p {{ font-size: 8.5pt; margin: 0 0 2.5mm; line-height: 1.4 }}
svg {{ display: block; margin: 0 auto }}
.edge {{ fill: none; stroke: #000; stroke-width: .5 }} .pad {{ fill: #d4d4d4 }} .pad1 {{ fill: url(#hatch); stroke: #000; stroke-width: .25 }}
.body {{ fill: none; stroke: #555; stroke-width: .2 }} .tht {{ fill: none; stroke: #aaa; stroke-width: .25 }}
text {{ text-anchor: middle; paint-order: stroke; stroke: #fff; stroke-width: .7; stroke-linejoin: round }}
.ref {{ font-weight: 700 }} .grey {{ fill: #777; font-size: 3px }}
svg.k {{ display: inline-block; vertical-align: -.7mm }}
table {{ width: 100%; border-collapse: collapse; font-size: 8.5pt }} th {{ text-align: left; border-bottom: .5mm solid #000; padding: 1mm 1.5mm }}
td {{ border-bottom: .2mm solid #999; padding: 1.75mm 1.5mm }} .c {{ font-weight: 700; white-space: nowrap }} .n {{ text-align: center }}
.bx {{ display: inline-block; white-space: nowrap; margin-right: 2mm }} .bx i {{ display: inline-block; width: 3.2mm; height: 3.2mm; border: .3mm solid #000; margin-right: 1mm; vertical-align: -.5mm }}
h2 {{ font-size: 10pt; margin: 5mm 0 1.5mm }}
</style><div class="p"><h1>Myco Host v1.1 : plan de pose, face avant</h1>
<p>Zone des composants agrandie {str(SCALE).replace('.', ',')}×. Sur chaque emplacement : repère, puis n° LCSC. <svg class="k" width="5mm" height="3.6mm" viewBox="0 0 5 3.6"><rect class="pad1" x=".2" y=".2" width="4.6" height="3.2"/></svg> = pin 1 (cathode pour D2 et D3).</p>
{svg}</div>
<div class="p"><h1>Myco Host v1.1 : liste de pose</h1>
<p>{nparts} composants CMS par carte, tous en face avant. Carte n° ________ &nbsp; Date ______________</p>
<table><tr><th>LCSC<th>Valeur<th>Boîtier<th>Qté<th>Emplacements<th>Attention</tr>{body}</table>
<h2>Après le reflow, au fer</h2>
<table><tr><td class="c" style="width:24mm">sans n° LCSC</td><td>Barrettes femelles 1×17, pas 2,54</td><td><span class="bx"><i></i>J1</span><span class="bx"><i></i>J2</span></td><td>Face avant</td></tr>
<tr><td class="c">{lcsc['BT1']}</td><td>Support de pile CR2032</td><td><span class="bx"><i></i>BT1</span></td><td>Au dos, en dernier</td></tr></table></div></html>"""
with tempfile.TemporaryDirectory(dir=Path.home()) as t:
    src = Path(t) / "sheet.html"; src.write_text(page, encoding="utf-8")
    pdf = Path(t) / "sheet.pdf"
    subprocess.run(["google-chrome", "--headless", "--disable-gpu", "--no-pdf-header-footer",
                    f"--print-to-pdf={pdf}", src.as_uri()], check=True, capture_output=True, timeout=50)
    OUT.write_bytes(pdf.read_bytes())
print("OK", OUT, nparts, "parts")
