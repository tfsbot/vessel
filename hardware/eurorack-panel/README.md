# Eurorack panel for the 5-inch Touch Display 2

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

## Portrait: read this first

The screen is 143.4 mm tall, but a 3U panel is only 128.5 mm. In portrait, the glass therefore overhangs the panel by about 7.5 mm at the top and the bottom.

- **Overhang:** the glass sits about 10 mm in front of the panels. It passes over the screws of the modules above and below, but covers them. To take those modules out, you have to remove Vessel first.
- **Where it fits best:** the top or bottom row of a case, or a row with blank panels or 1U tiles above and below it.
- **Rail screws:** the panel is 24 HP so that its rail screws sit outside the glass, where a screwdriver can reach them.

The landscape layout avoids all of this: at 30 HP, everything stays inside the 3U row.

## Printing

- **Material:** PETG, ASA or ABS. PLA can sag over time next to a warm Pi 5.
- **Orientation:** front face down on the bed. No supports are needed. A textured sheet gives the front a nice finish.
- **Settings:** 0.2 mm layers, 4 walls, at least 30% infill.
- **Test first:** the display dimensions come from Raspberry Pi's drawing, which says they are approximate. Hold the display against the print before you drill or glue anything.

## What you need

- **The panel:** your print.
- **Display screws:** 4 × M2.5 × 6 mm, from the eight that come with the display. Don't use longer screws: Raspberry Pi warns that a screw going too far into a mounting point can damage the panel. With the default settings, each screw goes 3.5 mm into the display.
- **Pi screws:** 4 × M2.5 × 8–10 mm. They cut their own thread into the printed standoffs. If you prefer M2.5 heat-set inserts, set `pi_pilot_d = 3.6`.
- **Rail screws:** 4 × M3 × 6 mm, plus nylon washers if you have them.
- **Ribbon cable:** the display's standard-to-mini cable. The Pi sits further from the display than on the usual back mount. If the cable doesn't reach, use a longer Raspberry Pi 5 display cable (standard to mini, 300 mm).
- **Power cable:** the display's power cable, which goes to the Pi's GPIO header.

## Assembly

1. Remove anything screwed into the display's four Pi mounting holes (the ones near the middle). With this design, only the corner mounting points touch the panel.
2. Plug the ribbon cable and the power cable into the display, and feed both through the opening in the panel.
3. Lay the display face down on a soft cloth and put the panel on it. Screw the four M2.5 × 6 screws from the back of the panel into the corner mounting points. Tighten them gently: they go into the display itself.
4. Screw the Pi onto the standoffs, components facing away from the panel. In portrait, put the USB/Ethernet end at the top; otherwise the Pi reaches the bottom rail.
5. Connect the ribbon cable to the Pi's CAM/DISP connector. Connect the power cable to the GPIO header as the display's leaflet shows.
6. Check that your case is deep enough. With the default 12 mm standoffs, the Pi's ports reach about 33 mm behind the panel front. USB plugs and the USB-C power cable need more room on top of that. A right-angle USB adapter helps in shallow cases.
7. Screw the panel onto the rails.

## Making the picture match

The Vessel image turns the Touch Display 2 to landscape. That suits the landscape panel, but on the portrait panel the picture will appear on its side. Add one of these lines to `~/.config/vessel/vessel.conf` (create the file if needed):

- `SCREEN_ROTATE=normal`, for portrait;
- `SCREEN_ROTATE=180`, for portrait if you printed with `flip_display = true`.

Then restart the Pi. Touch follows the picture by itself.

## Options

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
