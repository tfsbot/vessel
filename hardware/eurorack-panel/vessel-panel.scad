// Vessel Eurorack panel
// For the Raspberry Pi Touch Display 2 (5-inch) with a Raspberry Pi 5 on the back.
//
// The display sits in front of the panel. Its four corner mounting points (M2.5)
// screw onto the panel from behind. The Pi mounts on standoffs on the back of the panel.
// The ribbon and power cables pass through the opening in the middle.
//
// Print it front face down. No supports are needed. Units are mm.
//
// Coordinates: the origin is the panel's centre. Y is up. Z points into the case:
// the front face is at z = 0 and the back face is at z = panel_t. Looking down from +Z
// you see the back of the panel, so X is mirrored compared with the front.
//
// Display dimensions come from the official drawing (product brief RP-010430-MM-1, page 5).
// It says its dimensions are approximate: print a test before trusting a fit.

/* [Layout] */
// portrait = tall screen (wider than a 3U panel is tall; see README). landscape fits inside 3U.
orientation = "portrait"; // [portrait, landscape]
// Panel width in HP. 0 = automatic (portrait 24, landscape 30)
hp = 0;
// Turn the display upside down (the software can rotate the picture to match)
flip_display = false;

/* [Panel] */
panel_t = 3.0;
// Rail-screw slot length beyond the hole (lets the panel slide sideways a little)
rail_slot = 1.5;
rail_hole_d = 3.2;
// Gap kept free of parts behind the panel at the top and bottom, where the rails sit
rail_clear = 10.5;
// Stiffening ribs on the back, along the sides
ribs = true;
rib_t = 2.0;
rib_h = 5.0;
// Text engraved on the front strip beside the screen ("" for none)
label = "VESSEL";
label_size = 5;
label_depth = 0.6;

/* [Display screws] */
// Length of the M2.5 screws into the display's corner mounting points
display_screw_len = 6;
// How far a screw may go into a corner mounting point. Raspberry Pi warns that longer
// screws can hit the panel, so keep this small.
display_thread_max = 3.5;
display_screw_d = 2.9;
display_head_d = 5.6;

/* [Raspberry Pi 5] */
// Height of the standoffs from the back of the panel to the bottom of the Pi.
// 12 mm puts the board behind most rails.
pi_standoff = 12;
pi_boss_d = 6.5;
// 2.2 = M2.5 screw cut straight into the plastic; 3.6 = M2.5 heat-set insert
pi_pilot_d = 2.2;
// Which way the Pi's USB/Ethernet end points (portrait display coordinates, before any flip)
pi_usb_end = "top"; // [top, bottom]

/* [Hidden] */
$fn = 48;
eps = 0.01;
HP_PITCH = 5.08;
PANEL_H = 128.5;

// --- Touch Display 2 (5-inch), portrait. Origin at the glass centre; X as seen from behind.
GLASS = [91.46, 143.4];
GLASS_R = 5;
GLASS_T = 0.7;
// From the brief: the corner mounting faces are about 3 mm behind the metal back,
// which is about 7 mm behind the glass front.
DISP_FRAME_DEPTH = 7.2;   // glass front to metal back
DISP_BRACKET_DEPTH = 10.2; // glass front to the corner mounting faces (the rearmost part)
DISP_FRAME = [72.96, 122.74];
DISP_FRAME_Y0 = -GLASS[1]/2 + 12.8; // bottom edge of the metal back
BRACKET_HOLES = [for (sx=[-1,1], sy=[-1,1]) [sx*51/2, sy*103.7/2]];
PI_HOLE_Y = [-GLASS[1]/2 + 33.91, -GLASS[1]/2 + 33.91 + 58];
PI_HOLES = [for (sx=[-1,1], y=PI_HOLE_Y) [sx*49/2, y]];
// Openings for the cables. They include the FPC connector near the lower Pi holes
// and the power connector beside it.
CABLE_OPENINGS = [
	[[-15, -45], [15, -28]],
	[[-28.5, -31], [28.5, 12]]
];

// --- Raspberry Pi 5 board (85 x 56). Holes are 3.5 mm in from the edges; 58 x 49 apart.
PI_BOARD = [56, 85];
PI_BOARD_T = 1.6;
PI_PARTS_H = 17;     // tallest part above the board (USB / Ethernet)

// --- Derived values
hp_eff = hp > 0 ? hp : (orientation == "portrait" ? 24 : 30);
panel_w = hp_eff * HP_PITCH - 0.3;
rot = (orientation == "portrait" ? 0 : 90) + (flip_display ? 180 : 0);
glass_span = orientation == "portrait" ? GLASS : [GLASS[1], GLASS[0]];

function rot2(p, a) = [p[0]*cos(a) - p[1]*sin(a), p[0]*sin(a) + p[1]*cos(a)];

// Rail holes, Doepfer style: 7.5 mm from the left edge (front view) and 3 mm from top and bottom
rail_xs_front = [-panel_w/2 + 7.5, -panel_w/2 + 7.5 + (hp_eff - 3) * HP_PITCH];
RAIL_HOLES = [for (x = rail_xs_front, sy = [-1, 1]) [-x, sy * (PANEL_H/2 - 3)]];

pi_board_y = pi_usb_end == "top"
	? [PI_HOLE_Y[0] - 3.5, PI_HOLE_Y[1] + 23.5]
	: [PI_HOLE_Y[0] - 23.5, PI_HOLE_Y[1] + 3.5];

floor_t = display_screw_len - display_thread_max; // plastic under the screw head
cb_depth = max(0, panel_t - floor_t);

// --- Checks (they show in the console when you render)
band = PANEL_H/2 - rail_clear;
pi_corners = [for (x = [-PI_BOARD[0]/2, PI_BOARD[0]/2], y = pi_board_y) rot2([x, y], rot)];
pi_max_y = max([for (c = pi_corners) abs(c[1])]);
glass_x_edge = glass_span[0]/2;
rail_to_glass = min([for (h = RAIL_HOLES) abs(h[1]) > glass_span[1]/2 ? 99 : abs(h[0]) - glass_x_edge]);
echo(str("Panel: ", hp_eff, " HP = ", panel_w, " x ", PANEL_H, " mm, ", orientation));
echo(str("Screen overhangs the panel by ", max(0, (glass_span[1] - PANEL_H)/2), " mm at top and bottom"));
echo(str("Rail screws are ", rail_to_glass, " mm from the glass edge (99 = clear of it)"));
echo(str("Display screws: M2.5 x ", display_screw_len, " go ", display_screw_len - max(floor_t, panel_t - cb_depth), " mm into the display; counterbore ", cb_depth, " mm"));
echo(str("Depth behind the panel front: about ", panel_t + pi_standoff + PI_BOARD_T + PI_PARTS_H, " mm plus cables"));
echo(str("Pi board reaches ", pi_max_y, " mm from centre; rails start at ", band, " mm"));
if (glass_span[0] > panel_w) echo("WARNING: the screen is wider than the panel");
if (rail_to_glass < 5) echo("WARNING: rail screws are hard to reach past the screen; use a wider panel");
if (pi_max_y > band && pi_standoff < 11) echo("WARNING: the Pi reaches the rails; raise pi_standoff or change pi_usb_end");

// --- Parts
module rounded_rect(size, r) {
	offset(r) square([size[0] - 2*r, size[1] - 2*r], center = true);
}

module slot2d(d, len) {
	hull() for (dx = [-len, len]) translate([dx, 0]) circle(d = d);
}

module panel() {
	difference() {
		union() {
			translate([-panel_w/2, -PANEL_H/2, 0]) cube([panel_w, PANEL_H, panel_t]);
			// Pi standoffs
			for (h = PI_HOLES) let(p = rot2(h, rot))
				translate([p[0], p[1], panel_t - eps]) cylinder(d = pi_boss_d, h = pi_standoff + eps);
			// Ribs along the sides, kept clear of the rails
			if (ribs) for (sx = [-1, 1])
				translate([sx * (panel_w/2 - 9) - rib_t/2, -band, panel_t - eps])
					cube([rib_t, 2 * band, rib_h + eps]);
		}
		// Rail screw slots
		for (h = RAIL_HOLES) translate([h[0], h[1], -1])
			linear_extrude(panel_t + 2) slot2d(rail_hole_d, rail_slot);
		// Display screws, with a shallow counterbore at the back so the heads don't touch the rails
		for (h = BRACKET_HOLES) let(p = rot2(h, rot)) translate([p[0], p[1], 0]) {
			translate([0, 0, -1]) cylinder(d = display_screw_d, h = panel_t + 2);
			if (cb_depth > 0) translate([0, 0, panel_t - cb_depth]) cylinder(d = display_head_d, h = cb_depth + 1);
		}
		// Pi screw holes (stop 1 mm short of the front face)
		for (h = PI_HOLES) let(p = rot2(h, rot))
			translate([p[0], p[1], 1]) cylinder(d = pi_pilot_d, h = panel_t + pi_standoff);
		// Cable openings
		translate([0, 0, -1]) linear_extrude(panel_t + 2) rotate(rot) offset(r = 2) offset(delta = -2)
			union() for (o = CABLE_OPENINGS) translate(o[0]) square(o[1] - o[0]);
		// Label on the front, beside the screen (mirrored so it reads correctly from the front)
		if (label != "") mirror([1, 0, 0]) translate([0, 0, -eps]) linear_extrude(label_depth + eps)
			label_2d();
	}
}

// The label in front-view coordinates: on the left strip (portrait) or the bottom strip (landscape)
module label_2d() {
	if (orientation == "portrait") {
		strip_x = -(panel_w/2 + glass_span[0]/2) / 2;
		if (panel_w/2 - glass_span[0]/2 > label_size + 3)
			translate([strip_x, 0]) rotate(90)
				text(label, size = label_size, font = "Liberation Sans:style=Bold", halign = "center", valign = "center", spacing = 1.2);
	} else {
		strip_y = -(PANEL_H/2 + glass_span[1]/2) / 2;
		translate([0, strip_y])
			text(label, size = label_size, font = "Liberation Sans:style=Bold", halign = "center", valign = "center", spacing = 1.2);
	}
}

// Ghosts for the preview only (F5); they aren't part of the printed part
module display_ghost() {
	rotate([0, 0, rot]) {
		color("black", 0.6) translate([0, 0, -DISP_BRACKET_DEPTH])
			linear_extrude(GLASS_T) rounded_rect(GLASS, GLASS_R);
		color("silver", 0.5) translate([0, DISP_FRAME_Y0 + DISP_FRAME[1]/2, -DISP_BRACKET_DEPTH + GLASS_T])
			linear_extrude(DISP_FRAME_DEPTH - GLASS_T) square(DISP_FRAME, center = true);
	}
}

module pi_ghost() {
	rotate([0, 0, rot]) translate([0, 0, panel_t + pi_standoff]) {
		color("green", 0.6) translate([-PI_BOARD[0]/2, pi_board_y[0], 0]) cube([PI_BOARD[0], PI_BOARD[1], PI_BOARD_T]);
		// USB and Ethernet block at the USB end
		usb_y = pi_usb_end == "top" ? pi_board_y[1] - 21 : pi_board_y[0] - 2;
		color("silver", 0.6) translate([-PI_BOARD[0]/2 + 2, usb_y, PI_BOARD_T]) cube([PI_BOARD[0] - 4, 23, PI_PARTS_H - 1]);
	}
}

panel();
%display_ghost();
%pi_ghost();
