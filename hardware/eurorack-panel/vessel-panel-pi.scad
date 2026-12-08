// Vessel Eurorack panel, no screen
// For "a Rack module in your case": a Raspberry Pi 4 or 5 behind a panel, with an
// audio interface such as the Expert Sleepers ES-8 elsewhere in the case. No touchscreen:
// you patch over VNC. (For the touchscreen panels, see vessel-panel.scad and
// vessel-panel-7inch.scad.)
//
// The Pi lies flat on four standoffs on the back of the panel, components facing into the
// case, with its USB/Ethernet end pointing down. Everything behind the panel stays clear
// of the rails, so the panel is shallow enough for most skiffs. The power edge gets room
// for a right-angle USB-C plug.
//
// Print it front face down. No supports are needed. Units are mm.
//
// Coordinates: the origin is the panel's centre. Y is up. Z points into the case: the
// front face is at z = 0 and the back face is at z = panel_t. Looking down from +Z you see
// the back of the panel, so X is mirrored compared with the front.
//
// The Pi 4 and Pi 5 share the same board outline and mounting holes (Raspberry Pi's
// mechanical drawings), so one print fits both.

/* [Layout] */
// Panel width in HP
hp = 14;
// Which way the Pi's USB/Ethernet end points
pi_usb_end = "bottom"; // [bottom, top]
// Which Pi, for the preview and the notes in the console (the print is the same)
pi_model = 5; // [4, 5]
// Room between the Pi's power edge (USB-C, HDMI) and the panel's edge, for a right-angle
// USB-C plug. The other side gets what is left.
power_room = 12;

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
// Air slots in front of the Pi
vents = true;
vent_w = 26;
vent_h = 2.5;
vent_pitch = 6;
// Text engraved at the top of the front ("" for none)
label = "VESSEL";
label_size = 5;
label_depth = 0.6;

/* [Raspberry Pi] */
// Height of the standoffs from the back of the panel to the bottom of the Pi.
// 12 mm keeps the USB plugs behind the rails.
pi_standoff = 12;
pi_boss_d = 6.5;
// 2.2 = M2.5 screw cut straight into the plastic; 3.6 = M2.5 heat-set insert
pi_pilot_d = 2.2;

/* [Hidden] */
$fn = 48;
eps = 0.01;
HP_PITCH = 5.08;
PANEL_H = 128.5;

// --- Raspberry Pi 4 / 5 board, in Raspberry Pi's top view: origin at the board centre,
// USB/Ethernet end at +X, power/HDMI edge at -Y, GPIO header along +Y.
PI_BOARD = [85, 56];
PI_BOARD_T = 1.6;
PI_HOLES = [for (x = [-42.5 + 3.5, -42.5 + 3.5 + 58], y = [-24.5, 24.5]) [x, y]];
PI_PARTS_H = 17;        // tallest part above the board (USB / Ethernet)
PORT_OVERHANG = 2.5;    // USB/Ethernet past the board's end
SD_OVERHANG = 2.5;      // a microSD card past the other end
USBC_X = -42.5 + 3.5 + 7.7;   // power USB-C, along the power edge
USBC_OVERHANG = 1.2;

// --- Derived values
panel_w = hp * HP_PITCH - 0.3;
band = PANEL_H/2 - rail_clear;
// Board rotation: USB end down (-90) or up (+90). Board -Y (power edge) then faces
// back-view left (bottom) or right (top).
rot = pi_usb_end == "bottom" ? -90 : 90;
power_side = pi_usb_end == "bottom" ? -1 : 1;
// Board centre: the power edge sits power_room from the panel's edge; the SD-card end
// stops at the rail zone, which leaves the most room for plugs at the USB end.
pi_cx = power_side * (panel_w/2 - power_room - PI_BOARD[1]/2);
pi_cy = -power_side * (band - PI_BOARD[0]/2 - SD_OVERHANG);

function rot2(p, a) = [p[0]*cos(a) - p[1]*sin(a), p[0]*sin(a) + p[1]*cos(a)];
function place(p) = rot2(p, rot) + [pi_cx, pi_cy];   // board coords -> panel coords

// Rail holes, Doepfer style: 7.5 mm from the left edge (front view) and 3 mm from top and bottom
rail_xs_front = [-panel_w/2 + 7.5, -panel_w/2 + 7.5 + (hp - 3) * HP_PITCH];
RAIL_HOLES = [for (x = rail_xs_front, sy = [-1, 1]) [-x, sy * (PANEL_H/2 - 3)]];

holes = [for (h = PI_HOLES) place(h)];

// --- Checks (they show in the console when you render)
board_x = [pi_cx - PI_BOARD[1]/2, pi_cx + PI_BOARD[1]/2];
usb_face_y = place([PI_BOARD[0]/2 + PORT_OVERHANG, 0])[1];
sd_end_y = place([-PI_BOARD[0]/2 - SD_OVERHANG, 0])[1];
boss_reach = max([for (h = holes) abs(h[1])]) + pi_boss_d/2;
power_gap = panel_w/2 - (power_side < 0 ? -board_x[0] : board_x[1]) - USBC_OVERHANG;
other_gap = panel_w/2 - (power_side < 0 ? board_x[1] : -board_x[0]);
echo(str("Panel: ", hp, " HP = ", panel_w, " x ", PANEL_H, " mm, for a Raspberry Pi ", pi_model));
echo(str("Room for a right-angle USB-C plug: ", power_gap, " mm from the jack to the panel edge; ", other_gap, " mm on the other side"));
echo(str("Room for plugs at the USB end: ", PANEL_H/2 - abs(usb_face_y), " mm from the ports to the edge of the row"));
echo(str("Standoffs reach ", boss_reach, " mm from centre, the microSD card ", abs(sd_end_y), " mm; the rails start at ", band, " mm"));
echo(str("Depth behind the panel front: about ", panel_t + pi_standoff + PI_BOARD_T + PI_PARTS_H, " mm plus cables"));
if (other_gap < 1) echo("WARNING: the Pi is wider than the panel; use a wider panel or less power_room");
if (power_gap < 9) echo("WARNING: little room for a right-angle USB-C plug; raise power_room or hp");
if (boss_reach > band) echo("WARNING: the standoffs reach the rails");
if (abs(sd_end_y) > band + 0.01 && pi_standoff < 11) echo("WARNING: the microSD card reaches the rails; raise pi_standoff");
if (pi_model == 5) echo("NOTE: Pi 5: the Active Cooler fits; it sits below the USB ports' height");

// --- Parts
module slot2d(d, len) {
	hull() for (dx = [-len, len]) translate([dx, 0]) circle(d = d);
}

vent_x = [-vent_w/2, vent_w/2];
vent_rows = [for (y = [-band + 12 : vent_pitch : band - 14]) y];
function vent_ok(y) = min([for (h = holes) max(abs(h[1] - y) - vent_h/2 - pi_boss_d/2,
	max(vent_x[0] - h[0], h[0] - vent_x[1]) - pi_boss_d/2)]) > 1.5;

module panel() {
	difference() {
		union() {
			translate([-panel_w/2, -PANEL_H/2, 0]) cube([panel_w, PANEL_H, panel_t]);
			// Pi standoffs
			for (h = holes) translate([h[0], h[1], panel_t - eps]) cylinder(d = pi_boss_d, h = pi_standoff + eps);
			// Ribs along the sides, kept clear of the rails
			if (ribs) for (sx = [-1, 1])
				translate([sx * (panel_w/2 - 9) - rib_t/2, -band, panel_t - eps])
					cube([rib_t, 2 * band, rib_h + eps]);
		}
		// Rail screw slots
		for (h = RAIL_HOLES) translate([h[0], h[1], -1])
			linear_extrude(panel_t + 2) slot2d(rail_hole_d, rail_slot);
		// Pi screw holes (stop 1 mm short of the front face)
		for (h = holes) translate([h[0], h[1], 1]) cylinder(d = pi_pilot_d, h = panel_t + pi_standoff);
		// Air slots, kept clear of the standoffs and ribs
		if (vents) for (y = vent_rows) if (vent_ok(y))
			translate([0, y, -1]) linear_extrude(panel_t + 2)
				hull() for (x = vent_x) translate([x, 0]) circle(d = vent_h);
		// Label at the top of the front (mirrored so it reads correctly from the front)
		if (label != "") mirror([1, 0, 0]) translate([0, PANEL_H/2 - 13, -eps]) linear_extrude(label_depth + eps)
			text(label, size = label_size, font = "Liberation Sans:style=Bold", halign = "center", valign = "center", spacing = 1.2);
	}
}

// Ghost for the preview only (F5); it isn't part of the printed part
module pi_ghost() {
	translate([pi_cx, pi_cy, panel_t + pi_standoff]) rotate([0, 0, rot]) {
		color("green", 0.6) translate([-PI_BOARD[0]/2, -PI_BOARD[1]/2, 0]) cube([PI_BOARD[0], PI_BOARD[1], PI_BOARD_T]);
		// USB and Ethernet block at the USB end (the Pi 5 swaps Ethernet and USB)
		eth_y = pi_model == 5 ? [-28 + 2, -28 + 19] : [28 - 19, 28 - 2];
		color("silver", 0.6) translate([PI_BOARD[0]/2 - 21, -PI_BOARD[1]/2 + 2, PI_BOARD_T]) cube([21 + PORT_OVERHANG, PI_BOARD[1] - 4, PI_PARTS_H - 1]);
		color("dimgray", 0.6) translate([PI_BOARD[0]/2 - 21, eth_y[0], PI_BOARD_T]) cube([21 + PORT_OVERHANG + 0.2, eth_y[1] - eth_y[0], 13.5]);
		// Power USB-C on the power edge
		color("silver", 0.6) translate([USBC_X - 4.5, -PI_BOARD[1]/2 - USBC_OVERHANG, PI_BOARD_T]) cube([9, 7.5, 3.3]);
		// microSD card under the board
		color("blue", 0.6) translate([-PI_BOARD[0]/2 - SD_OVERHANG, -6, -1.5]) cube([15, 11, 1]);
		// Pi 5 Active Cooler
		if (pi_model == 5) color("gray", 0.5) translate([-10, -14, PI_BOARD_T]) cube([28, 28, 9]);
	}
}

panel();
%pi_ghost();
