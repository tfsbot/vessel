# Eurorack panels

3D-printable Eurorack panels that hold the Pi in your case:

- **[5-inch Touch Display 2 + Raspberry Pi 5](#5-inch-touch-display-2)**: 24 HP portrait or 30 HP landscape.
- **[Original 7-inch Touch Display + Raspberry Pi 4](#7-inch-touch-display-original)**: 42 HP, landscape.
- **[No screen, Raspberry Pi 4 or 5](#no-screen)**: 14 HP. For a Pi with an ES-8 and no touchscreen: a Rack module you patch over VNC.

## In a case

These are renders, not photos. Each one uses the panel's real model from `stl/` and the Touch Panel page as it looks on that screen. The other modules and the case are made-up stand-ins, and the panels haven't been printed and fitted yet.

| | Close up | The whole case |
|---|---|---|
| **5-inch, portrait (24 HP)** | ![5-inch portrait panel in a case, close up](in-case/case-portrait-hero.jpg) | ![5-inch portrait panel in a two-row case](in-case/case-portrait-wide.jpg) |
| **5-inch, landscape (30 HP)** | ![5-inch landscape panel in a case, close up](in-case/case-landscape-hero.jpg) | ![5-inch landscape panel in a two-row case](in-case/case-landscape-wide.jpg) |
| **Original 7-inch (42 HP)** | ![7-inch panel in a case, close up](in-case/case-orig7-hero.jpg) | ![7-inch panel in a two-row case](in-case/case-orig7-wide.jpg) |

To render them again, see [tools/case-scene](tools/case-scene/README.md).

## 5-inch Touch Display 2

This is a 3D-printable Eurorack panel. It holds the Raspberry Pi Touch Display 2 (5-inch) on the front and a Raspberry Pi 5 on the back. The display screws onto the panel through its four corner mounting points, using the M2.5 screws that come with it.

**Ready to print:** [`stl/vessel-panel-portrait.stl`](stl/vessel-panel-portrait.stl) and [`stl/vessel-panel-landscape.stl`](stl/vessel-panel-landscape.stl), with the default settings.

**To change something:** the model is [`vessel-panel.scad`](vessel-panel.scad), for [OpenSCAD](https://openscad.org) 2021.01 or newer. Open it, choose the options in the Customizer panel, press F6 to render, then use File > Export > STL. The STLs here were made with:

```
openscad -o stl/vessel-panel-portrait.stl -D 'orientation="portrait"' vessel-panel.scad
openscad -o stl/vessel-panel-landscape.stl -D 'orientation="landscape"' vessel-panel.scad
```

| Portrait, back | Portrait, front | Landscape, back |
|---|---|---|
| ![](render-portrait-back.png) | ![](render-portrait-front.png) | ![](render-landscape-back.png) |

There are two layouts:

| | Portrait (default) | Landscape |
|---|---|---|
| Width | 24 HP | 30 HP |
| Fits a 3U row | No: the screen overhangs 7.5 mm above and below | Yes |
| Layout | ![portrait](preview-portrait.png) | ![landscape](preview-landscape.png) |

In the pictures you are looking at the back of the panel. Grey is the panel; white areas are cut out. The blue rectangle is the screen, and the blue circles are its screw holes. Green is the Pi and its standoffs, and red is the rail screws. The orange bands are where the rails sit: nothing on the back of the panel goes into them.

### Portrait: read this first

The screen is 143.4 mm tall, but a 3U panel is only 128.5 mm. In portrait, the glass therefore overhangs the panel by about 7.5 mm at the top and the bottom.

- **Overhang:** the glass sits about 10 mm in front of the panels. It passes over the screws of the modules above and below, but covers them. To take those modules out, you have to remove Vessel first.
- **Where it fits best:** the top or bottom row of a case, or a row with blank panels or 1U tiles above and below it.
- **Rail screws:** the panel is 24 HP so that its rail screws sit outside the glass, where a screwdriver can reach them.

The landscape layout avoids all of this: at 30 HP, everything stays inside the 3U row.

### Printing

- **Material:** PETG, ASA or ABS. PLA can sag over time next to a warm Pi 5.
- **Orientation:** front face down on the bed. No supports are needed. A textured sheet gives the front a nice finish.
- **Settings:** 0.2 mm layers, 4 walls, at least 30% infill.
- **Test first:** the display dimensions come from Raspberry Pi's drawing, which says they are approximate. Hold the display against the print before you drill or glue anything.

### What you need

- **The panel:** your print.
- **Display screws:** 4 × M2.5 × 6 mm, from the eight that come with the display. Don't use longer screws: Raspberry Pi warns that a screw going too far into a mounting point can damage the panel. With the default settings, each screw goes 3.5 mm into the display.
- **Pi screws:** 4 × M2.5 × 8–10 mm. They cut their own thread into the printed standoffs. If you prefer M2.5 heat-set inserts, set `pi_pilot_d = 3.6`.
- **Rail screws:** 4 × M3 × 6 mm, plus nylon washers if you have them.
- **Ribbon cable:** the display's standard-to-mini cable. The Pi sits further from the display than on the usual back mount. If the cable doesn't reach, use a longer Raspberry Pi 5 display cable (standard to mini, 300 mm).
- **Power cable:** the display's power cable, which goes to the Pi's GPIO header.

### Assembly

1. Remove anything screwed into the display's four Pi mounting holes (the ones near the middle). With this design, only the corner mounting points touch the panel.
2. Plug the ribbon cable and the power cable into the display, and feed both through the opening in the panel.
3. Lay the display face down on a soft cloth and put the panel on it. Screw the four M2.5 × 6 screws from the back of the panel into the corner mounting points. Tighten them gently: they go into the display itself.
4. Screw the Pi onto the standoffs, components facing away from the panel. In portrait, put the USB/Ethernet end at the top; otherwise the Pi reaches the bottom rail.
5. Connect the ribbon cable to the Pi's CAM/DISP connector. Connect the power cable to the GPIO header as the display's leaflet shows.
6. Check that your case is deep enough. With the default 12 mm standoffs, the Pi's ports reach about 33 mm behind the panel front. USB plugs and the USB-C power cable need more room on top of that. A right-angle USB adapter helps in shallow cases.
7. Screw the panel onto the rails.

### Making the picture match

The Vessel image turns the Touch Display 2 to landscape. That suits the landscape panel, but on the portrait panel the picture will appear on its side. Add one of these lines to `~/.config/vessel/vessel.conf` (create the file if needed):

- `SCREEN_ROTATE=normal`, for portrait;
- `SCREEN_ROTATE=180`, for portrait if you printed with `flip_display = true`.

Then restart the Pi. Touch follows the picture by itself.

### Options

All of these appear in OpenSCAD's Customizer panel.

| Option | What it does |
|---|---|
| `orientation` | `portrait` or `landscape` |
| `hp` | Panel width in HP. `0` picks 24 for portrait and 30 for landscape. |
| `flip_display` | Mounts the display upside down. |
| `panel_t` | Panel thickness (3 mm). |
| `ribs` | Stiffening ribs on the back. |
| `label` | Text engraved beside the screen. Use `""` for none. |
| `display_screw_len`, `display_thread_max` | Screw length, and how far a screw may go into the display. |
| `pi_standoff` | Distance from the back of the panel to the Pi (12 mm). |
| `pi_pilot_d` | Hole in the standoffs: 2.2 for screws cut straight into the plastic, 3.6 for heat-set inserts. |
| `pi_usb_end` | Which way the Pi's USB end points. |
| `rail_clear` | Space kept free for the rails at the top and bottom (10.5 mm). |

When you render, the console lists the panel size and the screen overhang. It also lists the screw depths and how deep the build is. If something won't fit, it prints a warning.

[`tools/layout_preview.py`](tools/layout_preview.py) redraws the two layout pictures with Python and Pillow, using the same numbers as the model.

## 7-inch Touch Display (original)

For the original Raspberry Pi Touch Display (7-inch, 800 × 480) with a Raspberry Pi 4 on its back. The glass sits on the front of a 42 HP panel, and the rest of the display goes through the opening. The screen stands only 0.7 mm proud of the panel. Two printed clamps on the back screw into the display's four M3 mounting holes and press the panel against the glass. The Pi stays on the display's own standoffs.

**Ready to print:** [`stl/vessel-panel-7inch.stl`](stl/vessel-panel-7inch.stl) (the panel) and [`stl/vessel-panel-7inch-clamp.stl`](stl/vessel-panel-7inch-clamp.stl) (print two). The model is [`vessel-panel-7inch.scad`](vessel-panel-7inch.scad):

```
openscad -o stl/vessel-panel-7inch.stl -D 'part="panel"' vessel-panel-7inch.scad
openscad -o stl/vessel-panel-7inch-clamp.stl -D 'part="clamp"' vessel-panel-7inch.scad
```

| Back, with clamps, display and Pi | Front | Clamp, as printed | Layout (back view) |
|---|---|---|---|
| ![](render-7inch-back.png) | ![](render-7inch-front.png) | ![](render-7inch-clamp.png) | ![](preview-7inch.png) |

In the layout picture, grey is the panel and white is cut out. Blue is the glass, steel blue the clamps and the display's M3 holes, green the Pi 4, red the rail screw heads, and orange the bands where the rails sit.

### How it fits

The display's glass is 192.96 × 110.76 mm, nearly the whole height of a 3U panel (128.5 mm). Its metal back is 100.6 mm tall, so it fits between the rails. The numbers come from Raspberry Pi's mechanical drawing of the display (RP-008246-DS).

- **Glass:** 11 mm from the bottom of the panel, 6.7 mm from the top, 10 mm from each side. It covers no screws.
- **Rail screws:** their heads sit 1.7 mm from the glass corners. Use 44 HP (`hp = 44`) for more room.
- **Behind the panel:** the display's body stays 12.9 mm from the panel edges, and the ribbon cable's fold stays 11 mm from the bottom edge. The rails need 10.5 mm, so a gap remains.
- **The ribbon-cable side gets the wider strip.** The display's ribbon cable leaves its bottom edge and folds back behind it. The notch in the opening is for that fold. With `flip_display = true` the cable side is at the top; set `SCREEN_ROTATE=180` in `~/.config/vessel/vessel.conf` so the picture matches.
- **Depth:** about 38 mm behind the panel front, plus cables. The Pi's height on the display's standoffs is an estimate (15 mm from the display's metal back); measure yours.

### Printing

- **Material:** PETG, ASA or ABS.
- **Panel:** front face down, no supports. 0.2 mm layers, 4 walls, at least 30% infill.
- **Clamps:** print two, flat as the STL lies, no supports.
- **Check the fit:** the opening is 0.5 mm larger than the display's body all round. Before you screw anything, check that the body drops into the opening without forcing.

### What you need

- **The panel and two clamps:** your prints.
- **Clamp screws:** 4 × M3 × 6 mm. Each goes 2.5 mm into the display. Before using them, check how deep the display's M3 holes are: turn a screw in by hand and stop at the first resistance. If the holes are shallower than 2.5 mm, use shorter screws or raise `m3_screw_len`/`m3_thread_max` to match.
- **Rail screws:** 4 × M3 × 6 mm, plus nylon washers if you have them.
- **Optional:** thin foam tape (about 0.5 mm) on the clamp feet, if the clamps don't hold the glass firmly.
- **The display's own parts:** its ribbon cable, the jumper wires for power, and the Pi standoffs that come with it.

### Assembly

1. Lay the display face down on a soft cloth. Leave its adapter board and Pi standoffs on its back.
2. Put the panel on it, back side up, so the display's body goes through the opening and the ribbon cable's fold goes through the notch. The glass should cover the opening evenly.
3. Lay a clamp on each side, foot down on the panel and its two holes over the display's M3 holes. Screw them in with the M3 × 6 screws, gently: they go into the display itself.
4. Screw the Pi 4 onto the display's standoffs and connect the display's ribbon cable to the Pi's DISPLAY connector. Connect the power jumpers: 5V to GPIO pin 2 or 4, GND to pin 6.
5. Plug in the ES-8's USB cable and the power cable. A right-angle USB plug helps in shallow cases.
6. Screw the panel onto the rails.

Vessel leaves this display's picture as it is (it's already landscape). In the Touch Panel module, choose **Screen → 800 × 480 landscape**.

### Options

| Option | What it does |
|---|---|
| `hp` | Panel width in HP (42). 44 gives the rail screws more room. |
| `flip_display` | Mounts the display upside down, ribbon cable at the top. |
| `fpc_edge_margin` | Gap between the glass and the panel edge on the ribbon-cable side (11 mm). |
| `part` | `all` (preview), `panel` or `clamp`. |
| `body_clear` | Clearance around the display's body in the opening (0.5 mm). |
| `clamp_preload` | How much further the clamp's foot reaches than the display's back (0.3 mm), so it presses the panel. |
| `m3_boss_h` | Height of anything around the display's M3 holes above its metal back. 0 if they're flat; measure yours. |
| `m3_screw_len`, `m3_thread_max` | Clamp screw length, and how far a screw may go into the display. |
| `pi_above_back` | Estimated distance from the display's metal back to the Pi, for the depth figure and the preview. |
| `ribs`, `label`, `panel_t`, `rail_clear` | As for the 5-inch panel. |

When you render, the console lists the panel size, where the glass sits, how close the rail screws are, what's behind the panel near the rails, and the screw depths. If something won't fit, it prints a warning.

## No screen

For "a Rack module in your case": a Raspberry Pi 4 or 5 behind a 14 HP panel, with an ES-8 (or another audio interface) elsewhere in the case. You patch over VNC from your computer. The Pi lies flat on four standoffs, components facing into the case and its USB/Ethernet end pointing down. Nothing behind the panel goes into the rail zones, and the build is about 34 mm deep plus cables, so it fits most skiffs.

**Ready to print:** [`stl/vessel-panel-pi.stl`](stl/vessel-panel-pi.stl). The Pi 4 and Pi 5 have the same board outline and mounting holes, so the same print fits both. The model is [`vessel-panel-pi.scad`](vessel-panel-pi.scad):

```
openscad -o stl/vessel-panel-pi.stl vessel-panel-pi.scad
```

| Back, with a Pi 5 | Front |
|---|---|
| ![](render-pi-back.png) | ![](render-pi-front.png) |

### How it fits

- **Width:** the Pi is 56 mm wide and the panel 70.8 mm. The Pi sits to one side, so its power edge (USB-C and HDMI) has 10.8 mm of room for a right-angle USB-C plug. The other side has 2.8 mm.
- **Height:** the microSD end stops where the top rail zone starts. That leaves 28 mm below the USB and Ethernet ports to the edge of the row.
- **Depth:** about 34 mm behind the panel front with the 12 mm standoffs, plus the plugs. The Pi 5's Active Cooler fits: it's lower than the USB ports.
- **Air:** slots in the panel let air reach the underside of the Pi.

### Printing

- **Material:** PETG, ASA or ABS. PLA can sag over time next to a warm Pi.
- **Orientation:** front face down, no supports. 0.2 mm layers, 4 walls, at least 30% infill.

### What you need

- **The panel:** your print.
- **Pi screws:** 4 × M2.5 × 8–10 mm. They cut their own thread into the printed standoffs. For M2.5 heat-set inserts, set `pi_pilot_d = 3.6`.
- **Rail screws:** 4 × M3 × 6 mm, plus nylon washers if you have them.
- **Power:** a right-angle USB-C cable (the plug turns along the edge of the Pi), from the Pi's own power supply. See [Power](../../docs/HARDWARE.md#power).
- **USB to the ES-8:** a short USB cable, ideally with a right-angle USB-A plug at the Pi end. The ES-8's USB socket is on its back.

### Assembly

1. Put the microSD card in the Pi first: once the Pi is on the panel, the slot faces the panel.
2. Screw the Pi onto the standoffs, components facing away from the panel, USB/Ethernet end at the bottom.
3. Plug in the power cable and the USB cable to the ES-8.
4. Screw the panel onto the rails.

### In a metal case

Not yet measured with this panel; these are what to expect.

- **Wi-Fi:** an aluminium or steel case blocks most of the Pi's Wi-Fi. The printed panel itself lets the signal through, so the front of the case is its way out. A case with a closed lid, or one in a metal rack, may leave you with a weak link. If VNC is slow or drops, use the Pi's Ethernet port instead (it's at the bottom of the Pi, inside the case), or a USB Wi-Fi adapter with an antenna outside the case.
- **Noise:** the Pi is a busy digital circuit next to analog modules. Most of its noise travels on power and ground, not through the air. A separate USB-C supply is the quietest way to power the Pi. If you power it from your case, follow [Powering the Pi from your Eurorack case](../../docs/HARDWARE.md#powering-the-pi-from-your-eurorack-case). If you hear a whine that follows what the Pi is doing, try a ferrite clip on the USB cable to the ES-8, or move the Pi further from sensitive modules such as VCOs and filters.
- **Shielding is a trade-off:** a grounded metal sheet behind the panel would contain the Pi's noise, but it also blocks Wi-Fi. Try without it first.

### Options

| Option | What it does |
|---|---|
| `hp` | Panel width in HP (14). |
| `pi_usb_end` | Which way the Pi's USB end points: `bottom` or `top`. |
| `pi_model` | 4 or 5: only changes the preview and the notes in the console. |
| `power_room` | Room between the Pi's power edge and the panel edge (12 mm), for the USB-C plug. |
| `vents` | Air slots in front of the Pi. |
| `pi_standoff`, `pi_pilot_d`, `ribs`, `label`, `panel_t`, `rail_clear` | As for the 5-inch panel. |

When you render, the console lists the panel size and the room for the plugs. It also lists how close the standoffs and the microSD card come to the rails, and the depth. If something won't fit, it prints a warning.
