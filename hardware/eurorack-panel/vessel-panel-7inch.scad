// Vessel Eurorack panel, 7-inch
// For the original Raspberry Pi Touch Display (7-inch, 800 x 480) with a Raspberry Pi 4
// on its back. (For the 5-inch Touch Display 2, see vessel-panel.scad.)
//
// The display's glass sits on the front of the panel and the rest of the display goes
// through the opening, so the screen stands only 0.7 mm proud. Two printed clamps on the
// back screw into the display's four M3 mounting holes and press the panel against the
// glass. The Pi stays on the display's own standoffs, as Raspberry Pi intends.
//
// Print the panel front face down and the two clamps flat. No supports are needed.
// Units are mm.
//
// Coordinates: the origin is the panel's centre. Y is up. Z points into the case: the
// front face is at z = 0 and the back face is at z = panel_t. Looking down from +Z you see
// the back of the panel, as in the drawing's back view, so X is mirrored compared with
// the front.
//
// Display dimensions come from Raspberry Pi's mechanical drawing (RP-008246-DS, "LCD
// module drawing"; tolerance +/-0.2 mm unless marked). Print a test before trusting a fit.

/* [Layout] */
// Panel width in HP. 42 leaves the rail screws just clear of the glass corners; 44 gives more room.
hp = 42;
// Turn the display upside down, so its ribbon cable is at the top (Vessel can turn the picture to match)
flip_display = false;
// Gap between the glass and the panel's edge on the ribbon-cable side. Keeps the folded ribbon
// cable clear of the rail. The other side gets what is left.
fpc_edge_margin = 11.0;
// What to make: the panel, one clamp (print two), or everything in place (preview)
part = "all"; // [all, panel, clamp]

/* [Panel] */
panel_t = 3.0;
// Rail-screw slot length beyond the hole (lets the panel slide sideways a little)
rail_slot = 1.5;
rail_hole_d = 3.2;
rail_head_d = 5.6;
// Gap kept free of parts behind the panel at the top and bottom, where the rails sit
rail_clear = 10.5;
// Clearance around the display's body in the opening
body_clear = 0.5;
// Stiffening ribs on the back, along the sides
ribs = true;
rib_t = 2.0;
rib_h = 5.0;
// Text engraved on the front, on the strip beside the ribbon-cable edge ("" for none)
label = "VESSEL";
label_size = 5;
label_depth = 0.6;

/* [Clamps] */
clamp_t = 4.0;
clamp_w = 12;
// How far the clamp's foot reaches onto the back of the panel
clamp_foot = 9;
// Extra length on the foot, so the clamp presses the panel before its screws bottom out
clamp_preload = 0.3;
// Height of anything around the display's M3 holes above its metal back (0 = flat; measure yours)
m3_boss_h = 0;
// M3 screws into the display: length, and how far they may go in
m3_screw_len = 6;
m3_thread_max = 2.5;
m3_clear_d = 3.4;
m3_head_d = 6.0;

/* [Raspberry Pi 4] */
// Distance from the display's metal back to the bottom of the Pi, on the display's own
// standoffs. An estimate: measure yours.
pi_above_back = 15;
// Which way the Pi's USB/Ethernet end points (back view, before any flip)
pi_usb_end = "right"; // [left, right]

/* [Hidden] */
$fn = 48;
eps = 0.01;
HP_PITCH = 5.08;
PANEL_H = 128.5;

// --- The display, in its back view with the ribbon cable at the bottom. D() takes distances
// from the glass's left and bottom edges, as the drawing gives them, and returns
// coordinates from the glass centre.
GLASS = [192.96, 110.76];
GLASS_R = 6;
GLASS_T = 0.7;
MODULE_T = 5.96;                         // glass front to metal back
BODY_DEPTH = MODULE_T - GLASS_T;         // glass back to metal back
function D(dx, dy) = [-GLASS[0]/2 + dx, -GLASS[1]/2 + dy];
BACK_X = [12.54, 12.54 + 164.9];          // metal back
BACK_Y = [3.53, 3.53 + 100.6];
BODY_X = [11.89, 11.89 + 166.2];          // the module's frame, a little wider than the back
M3_HOLES = [for (x = [12.54 + 20, 12.54 + 20 + 126.2], y = [3.53 + 20, 3.53 + 20 + 65.65]) D(x, y)];
PI_HOLES = [for (x = [12.54 + 48.45, 12.54 + 48.45 + 58], y = [3.53 + 30.8, 3.53 + 30.8 + 49]) D(x, y)];
// The ribbon cable leaves the bottom edge of the module and folds back behind it
FPC_X = [74, 118];

// --- Raspberry Pi 4 board (85 x 56). Holes are 3.5 mm in from the edges; 58 x 49 apart.
PI_BOARD = [85, 56];
PI_BOARD_T = 1.6;
PI_PARTS_H = 16;     // tallest part above the board (USB / Ethernet)

// --- Derived values
panel_w = hp * HP_PITCH - 0.3;
rot = flip_display ? 180 : 0;
disp_cy = -PANEL_H/2 + fpc_edge_margin + GLASS[1]/2;   // glass centre, before the flip

function rot2(p, a) = [p[0]*cos(a) - p[1]*sin(a), p[0]*sin(a) + p[1]*cos(a)];
function place(p) = rot2([p[0], p[1] + disp_cy], rot);    // display coords -> panel coords

// Rail holes, Doepfer style: 7.5 mm from the left edge (front view) and 3 mm from top and bottom
rail_xs_front = [-panel_w/2 + 7.5, -panel_w/2 + 7.5 + (hp - 3) * HP_PITCH];
RAIL_HOLES = [for (x = rail_xs_front, sy = [-1, 1]) [-x, sy * (PANEL_H/2 - 3)]];

body_lo = D(BODY_X[0], BACK_Y[0]);
body_hi = D(BODY_X[1], BACK_Y[1]);
cut_lo = body_lo - [body_clear, body_clear];
cut_hi = body_hi + [body_clear, body_clear];
fpc_lo = D(FPC_X[0], 0);
fpc_hi = D(FPC_X[1], BACK_Y[0]);

// Clamps (display coords): one on each side, across both M3 holes on that side
clamp_y = [M3_HOLES[0][1] - clamp_w/2, M3_HOLES[1][1] + clamp_w/2];
function clamp_x(side) = side < 0
	? [cut_lo[0] - 1.5 - clamp_foot, M3_HOLES[0][0] + clamp_w/2]
	: [M3_HOLES[2][0] - clamp_w/2, cut_hi[0] + 1.5 + clamp_foot];
z_back = panel_t;                       // back face of the panel
z_metal = BODY_DEPTH + m3_boss_h;        // where the clamp rests on the display (glass back is at z = 0)
floor_t = m3_screw_len - m3_thread_max; // plastic under the screw head
cb_depth = max(0, clamp_t - floor_t);

pi_x = pi_usb_end == "right"
	? [PI_HOLES[0][0] - 3.5, PI_HOLES[0][0] - 3.5 + PI_BOARD[0]]
	: [PI_HOLES[2][0] + 3.5 - PI_BOARD[0], PI_HOLES[2][0] + 3.5];
pi_y = [PI_HOLES[0][1] - 3.5, PI_HOLES[0][1] - 3.5 + PI_BOARD[1]];

// --- Checks (they show in the console when you render)
band = PANEL_H/2 - rail_clear;
function span_y(lo, hi) = let(a = place(lo), b = place(hi)) [min(a[1], b[1]), max(a[1], b[1])];
glass_y = span_y(D(0, 0), D(GLASS[0], GLASS[1]));
body_y = span_y(cut_lo, cut_hi);
fpc_y = span_y(fpc_lo, fpc_hi);
clamp_ys = span_y([0, clamp_y[0]], [0, clamp_y[1]]);
pi_ys = span_y([0, pi_y[0]], [0, pi_y[1]]);
function gap_to_glass(h) = let(
	dx = max(abs(h[0]) - GLASS[0]/2, 0),
	dy = max(max(glass_y[0] - h[1], h[1] - glass_y[1]), 0))
	sqrt(dx*dx + dy*dy) - rail_head_d/2;
rail_gap = min([for (h = RAIL_HOLES) gap_to_glass(h)]);
foot_outer = max(abs(clamp_x(-1)[0]), abs(clamp_x(1)[1]));
rib_inner = panel_w/2 - 9 - rib_t/2;
echo(str("Panel: ", hp, " HP = ", panel_w, " x ", PANEL_H, " mm. Screen 0.7 mm proud of the front"));
echo(str("Glass edges: ", PANEL_H/2 + glass_y[0], " mm from the bottom, ", PANEL_H/2 - glass_y[1], " mm from the top; ", (panel_w - GLASS[0])/2, " mm from each side"));
echo(str("Rail screw heads are ", rail_gap, " mm from the glass"));
echo(str("Behind the panel, nearest the rails: display body ", min(PANEL_H/2 + body_y[0], PANEL_H/2 - body_y[1]), " mm, ribbon fold ", min(PANEL_H/2 + fpc_y[0], PANEL_H/2 - fpc_y[1]), " mm, clamps ", min(PANEL_H/2 + clamp_ys[0], PANEL_H/2 - clamp_ys[1]), " mm from the panel edge; the rails use ", rail_clear, " mm"));
echo(str("Clamps: M3 x ", m3_screw_len, " go ", m3_screw_len - (clamp_t - cb_depth), " mm into the display; foot ", z_metal - z_back + clamp_preload, " mm tall"));
echo(str("Depth behind the panel front: about ", BODY_DEPTH + pi_above_back + PI_BOARD_T + PI_PARTS_H, " mm plus cables (Pi height is an estimate)"));
if (GLASS[0] > panel_w) echo("WARNING: the screen is wider than the panel");
if (rail_gap < 1) echo("WARNING: rail screw heads touch the glass; use a wider panel or change fpc_edge_margin");
if (body_y[0] < -band || body_y[1] > band) echo("WARNING: the display's body reaches the rails");
if (fpc_y[0] < -band || fpc_y[1] > band) echo("WARNING: the ribbon-cable fold reaches the rails; raise fpc_edge_margin");
if (glass_y[0] < -PANEL_H/2 || glass_y[1] > PANEL_H/2) echo("WARNING: the glass overhangs the panel");
if (clamp_ys[0] < -band || clamp_ys[1] > band) echo("WARNING: the clamps reach the rails");
if (ribs && foot_outer > rib_inner - 0.5) echo("WARNING: the clamp feet hit the ribs; turn ribs off or use a wider panel");
if (pi_ys[0] < -band || pi_ys[1] > band) echo("NOTE: the Pi reaches over the rails; fine if it sits behind them");

// --- Parts
module rounded_rect(size, r) {
	offset(r) square([size[0] - 2*r, size[1] - 2*r], center = true);
}

module slot2d(d, len) {
	hull() for (dx = [-len, len]) translate([dx, 0]) circle(d = d);
}

module on_display() {
	rotate([0, 0, rot]) translate([0, disp_cy, 0]) children();
}

module rect2d(lo, hi, r = 0) {
	translate(lo) if (r > 0) offset(r) offset(delta = -r) square(hi - lo); else square(hi - lo);
}

module panel() {
	difference() {
		union() {
			translate([-panel_w/2, -PANEL_H/2, 0]) cube([panel_w, PANEL_H, panel_t]);
			// Ribs along the sides, kept clear of the rails
			if (ribs) for (sx = [-1, 1])
				translate([sx * (panel_w/2 - 9) - rib_t/2, -band, panel_t - eps])
					cube([rib_t, 2 * band, rib_h + eps]);
		}
		// Rail screw slots
		for (h = RAIL_HOLES) translate([h[0], h[1], -1])
			linear_extrude(panel_t + 2) slot2d(rail_hole_d, rail_slot);
		// Opening for the display's body, and for the ribbon cable where it folds back
		on_display() translate([0, 0, -1]) linear_extrude(panel_t + 2) {
			rect2d(cut_lo, cut_hi, 1);
			rect2d(fpc_lo - [1, 0], [fpc_hi[0] + 1, cut_lo[1] + 2], 1);
		}
		// Label on the front, beside the ribbon-cable edge (mirrored so it reads from the front)
		if (label != "") mirror([1, 0, 0]) translate([0, 0, -eps]) linear_extrude(label_depth + eps)
			label_2d();
	}
}

// The label in front-view coordinates, centred on the wider strip (the ribbon-cable side)
module label_2d() {
	strip = fpc_edge_margin;
	sy = flip_display ? 1 : -1;
	if (strip > label_size + 3)
		translate([0, sy * (PANEL_H/2 - strip/2)])
			text(label, size = label_size, font = "Liberation Sans:style=Bold", halign = "center", valign = "center", spacing = 1.2);
}

// One clamp, in place (display coords; z from the glass back = panel front)
module clamp(side) {
	x = clamp_x(side);
	inner = side < 0 ? [cut_lo[0] + 0.5, x[1]] : [x[0], cut_hi[0] - 0.5];   // rests on the display
	foot = side < 0 ? [x[0], cut_lo[0] - 1.5] : [cut_hi[0] + 1.5, x[1]];   // rests on the panel
	holes = [for (h = M3_HOLES) if (sign(h[0]) == side) h];
	difference() {
		union() {
			// Bar above the display's back
			translate([x[0], clamp_y[0], z_metal]) cube([x[1] - x[0], clamp_y[1] - clamp_y[0], clamp_t]);
			// Foot down onto the panel
			translate([foot[0], clamp_y[0], z_back - clamp_preload]) cube([foot[1] - foot[0], clamp_y[1] - clamp_y[0], z_metal - z_back + clamp_preload + eps]);
		}
		for (h = holes) translate([h[0], h[1], 0]) {
			translate([0, 0, z_metal - 1]) cylinder(d = m3_clear_d, h = clamp_t + 2);
			if (cb_depth > 0) translate([0, 0, z_metal + clamp_t - cb_depth]) cylinder(d = m3_head_d, h = cb_depth + 1);
		}
	}
}

// A clamp laid flat for printing (its top face down)
module clamp_print() {
	x = clamp_x(-1);
	translate([0, 0, z_metal + clamp_t]) mirror([0, 0, 1])
		translate([-(x[0] + x[1])/2, -(clamp_y[0] + clamp_y[1])/2, 0]) clamp(-1);
}

// Ghosts for the preview only (F5); they aren't part of the printed part
module display_ghost() {
	on_display() {
		color("black", 0.6) translate([0, 0, -GLASS_T]) linear_extrude(GLASS_T) rounded_rect(GLASS, GLASS_R);
		color("silver", 0.5) linear_extrude(BODY_DEPTH) rect2d(body_lo, body_hi);
		color("orange", 0.5) linear_extrude(BODY_DEPTH) rect2d(fpc_lo, [fpc_hi[0], body_lo[1]]);
	}
}

module pi_ghost() {
	on_display() translate([0, 0, BODY_DEPTH + pi_above_back]) {
		color("green", 0.6) translate([pi_x[0], pi_y[0], 0]) cube([PI_BOARD[0], PI_BOARD[1], PI_BOARD_T]);
		usb_x = pi_usb_end == "right" ? pi_x[1] - 21 : pi_x[0] - 2;
		color("silver", 0.6) translate([usb_x, pi_y[0] + 2, PI_BOARD_T]) cube([23, PI_BOARD[1] - 4, PI_PARTS_H - 1]);
	}
}

if (part == "panel") panel();
else if (part == "clamp") clamp_print();
else {
	panel();
	on_display() for (s = [-1, 1]) color("steelblue") clamp(s);
	%display_ghost();
	%pi_ghost();
}
