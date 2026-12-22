// Solder-paste stencil jig for the Myco Mini host PCB v1.1 (front side).
// Outline copied from Edge.Cuts of myco-mini-host-pcb.kicad_pcb, KiCad
// coordinates in mm. Y is flipped below so the model is seen from the PCB front.
// Export: openscad -D 'part="jig"' -o stencil_jig.stl stencil_jig.scad

part = "jig";            // "jig" or "fit_test"

// --- Adjust these after the fit test / measuring a real board ---
clearance     = 0.20;    // per side, around the component area
pocket_depth  = 1.40;    // below the 1.6 mm board: it must sit slightly proud
stencil_clear = 0.30;    // per side, between the stencil sheet and its stops
// ---------------------------------------------------------------
probe_clear   = 0.50;    // looser around the probe: the upper body does the locating
floor_t       = 3.40;    // floor under the PCB
stencil       = [130, 180];  // supplied stencil sheet, centered on the board (measured)
plate         = [150, 200];  // leaves 10 mm all around for tape
plate_center  = [77.75, 89.7];
corner_r      = 6;
stop_h        = 1.0;     // stencil stops: height, width, arm length
stop_w        = 3;
stop_l        = 15;

outline = [[51.02,20.5],[104.48,20.5],[103.28,71.03],[88.612,89.5],
           [88.612,151.8],[78.612,158.9],[68.612,151.8],[68.612,89.5],[52.22,71.03]];
shoulder_y = 89.5;
hole       = [56.464, 63.692];  // board mounting hole, 5.0 mm
// Push-out holes, both under areas without paste apertures
push = [[77.75, 30, 14], [78.612, 125, 14]];

total = floor_t + pocket_depth;
e = 0.01;
$fn = 64;

module pocket2d() {
    offset(delta = clearance) polygon(outline);
    intersection() {
        offset(delta = probe_clear) polygon(outline);
        translate([0, shoulder_y + 2]) square([200, 100]);
    }
    // Corner relief: printed inner corners are rounded, and so are the milled
    // inner corners of the board at the shoulders.
    for (p = outline) translate(p) circle(r = 1.2);
}

module rrect(s, r, inset = 0)
    translate(plate_center) offset(r = r - inset) square([s[0]-2*r, s[1]-2*r], center = true);

module key_pin()   // stops the board being inserted face down
    translate([hole[0], hole[1], floor_t - e]) {
        cylinder(d = 4.2, h = 0.6 + e);
        translate([0, 0, 0.6]) cylinder(d1 = 4.2, d2 = 3.4, h = 0.4);
    }

module label(t, x, y, size)   // undo the global Y flip for the text
    translate([x, y, total - 0.4]) mirror([0, 1, 0])
        linear_extrude(1) text(t, size = size, halign = "center", valign = "center",
                               font = "DejaVu Sans:style=Bold");

module stencil_stops()   // raised corner stops around the stencil sheet
    translate([plate_center[0], plate_center[1], total - e]) linear_extrude(stop_h + e)
        difference() {
            offset(delta = stop_w) stencil_gap2d();
            stencil_gap2d();
            // keep the sides open for the tape hinge and for fingers
            square([stencil[0] - 2*stop_l, 300], center = true);
            square([300, stencil[1] - 2*stop_l], center = true);
            // open corners: a sharp sheet corner must not hit a rounded print corner
            for (x = [-1, 1], y = [-1, 1])
                translate([x*stencil[0]/2, y*stencil[1]/2]) square(6, center = true);
        }

module stencil_gap2d() square([stencil[0] + 2*stencil_clear, stencil[1] + 2*stencil_clear], center = true);

module jig() {
    difference() {
        union() {
            // small bottom chamfer against elephant foot
            hull() {
                linear_extrude(e) rrect(plate, corner_r, 0.6);
                translate([0, 0, 0.6]) linear_extrude(total - 0.6) rrect(plate, corner_r);
            }
        }
        translate([0, 0, floor_t]) linear_extrude(total) pocket2d();
        for (p = push) translate([p[0], p[1], -1]) cylinder(d = p[2], h = total + 2);
        label("MYCO HOST", 42, 150, 4.2);
        label("v1.1", 42, 159, 4.2);
        label("FACE AVANT", 114, 150, 4.2);
        label("VISIBLE", 114, 159, 4.2);
    }
    key_pin();
    stencil_stops();
}

module fit_test() {   // thin ring around the component area only
    difference() {
        translate([0, 0, floor_t - 0.8]) linear_extrude(0.8 + pocket_depth)
            intersection() {
                offset(r = 6) polygon(outline);
                translate([0, 0]) square([200, 96]);
            }
        translate([0, 0, floor_t]) linear_extrude(total) pocket2d();
        translate([0, 0, -1]) linear_extrude(20) difference() {
            offset(delta = -4) polygon(outline);
            translate(hole) circle(d = 14);
        }
    }
    key_pin();
}

mirror([0, 1, 0]) translate([-plate_center[0], -plate_center[1], part == "jig" ? 0 : -(floor_t - 0.8)])
    if (part == "jig") jig(); else fit_test();
