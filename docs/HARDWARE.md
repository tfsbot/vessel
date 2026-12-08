# Hardware notes

## Power

The Pi 5 wants **5.1 V at up to 5 A** over USB-C. With Rack running, a touchscreen and the
ES-8, a Pi 5 typically draws 8–10 W, and up to about 15 W at peak.

- **The official Raspberry Pi 27 W USB-C supply is the simple, reliable choice.**
- **Phone chargers aren't enough.** The Pi reports under-voltage and slows its CPU, and you hear dropouts. Check with `vcgencmd get_throttled`: `0x0` means all is well.
- **3 A supplies work, with a catch.** The Pi limits its USB ports to 600 mA in total. The ES-8 is powered by your case, so that's usually fine.

### Raspberry Pi 4

A Pi 4 wants **5.1 V at 3 A** over USB-C; the official 15 W supply is the simple choice. It draws less than a Pi 5, but its USB ports share 1.2 A in total.

The Pi 4 has about half the CPU of a Pi 5, and Vessel draws Rack's VNC screen on the CPU. Keep patches smaller, watch Rack's CPU meter, and close the VNC viewer when you're playing.

How much fits, measured on a 4 GB Pi 4 with the touchscreen running. Each test voice was five Fundamental modules (LFO, VCO, VCF, ADSR, VCA), playing through PulseAudio to an output like Vessel Listen at 48 kHz with block size 1024. Not yet measured with the ES-8. Lighter modules fit more; the VCF is one of the heavier ones.

| Rack's engine threads (Engine menu) | Plays without dropouts | Drops out at |
|---|---|---|
| 1 (Vessel's default) | 10 voices, about 50 modules | 12 voices |
| 2 | about 11 voices | 12 voices |
| 3 | about 14 voices | 16 voices |

Extra threads help less than you'd expect, because each one keeps a whole CPU core busy and the Pi 4 has four, shared with the VNC screen and the touchscreen.

### Powering the Pi from your Eurorack case

- **The +5 V rail is rarely enough.** Many cases have no +5 V rail, or only a few hundred mA, which isn't enough. For example, Tiptop Zeus rails are about 170–300 mA at 5 V.
- **Converting from +12 V can work, if your case has headroom.** Use a 12 V → 5 V step-down (buck) converter rated for 5 A, set to about 5.1 V. It draws about 1 A from +12 V in normal use and up to 1.5 A at peak. Add up your modules' +12 V draw first. If the Pi would push your supply past about 80% of its +12 V rating, use a separate supply instead.
- **Watch for noise.** A switching converter can put whine into your audio. Use a filtered converter, give it its own bus header, and keep its wires away from audio cables.
- **Fuse it.** Feeding 5 V into the GPIO pins skips the protection on the Pi's USB-C input. Put a fuse (about 3–4 A) between the converter and the Pi.
- **Tell the Pi.** Any supply that isn't USB-C PD can't tell the Pi it can deliver 5 A. Add `usb_max_current_enable=1` to `/boot/firmware/config.txt`, or the USB ports stay limited to 600 mA.

## Audio interfaces

For Rack to send CV (pitch, envelopes, gates) to your modules, an interface needs:

- **DC-coupled outputs.** Most audio interfaces block steady voltages.
- **USB class compliance (USB Audio Class 2).** It must work on Linux without a driver.
- **Power from your case or its own supply**, not from the Pi's USB port.

The Expert Sleepers ES-8 has all three, plus its own Rack module in Vessel. With another
interface, use Rack's Audio-8 or Audio-16 module.

## Touchscreens

- **Touch Display 2 (5" or 7"):** a portrait screen. Vessel turns it landscape by itself.
- **The original 7" Touch Display (800 × 480):** already landscape, so Vessel leaves it as it is. Connect its ribbon cable to the Pi 4's DISPLAY connector. Power it from the Pi with its jumper wires: 5V to GPIO pin 2 or 4, GND to pin 6. In the Touch Panel module, choose **Screen → 800 × 480 landscape**.
- Touch follows the picture by itself. To turn the picture another way, set `SCREEN_ROTATE` (see `/etc/vessel/vessel.conf`).

## Network

- Ethernet is best for Ableton timing (RackBridge) and for VNC.
- Vessel turns Wi-Fi power saving off, which helps a lot on Wi-Fi.
- A metal case blocks most of the Pi's Wi-Fi. A plastic panel in front of the Pi lets it out. If the link is weak, use Ethernet or a USB Wi-Fi adapter with its antenna outside the case.

## Mounting it in your case

[`hardware/eurorack-panel`](../hardware/eurorack-panel) has a 3D-printable Eurorack panel for the 5-inch Touch Display 2 with the Pi 5 on its back. It comes in portrait (24 HP; the screen overhangs the 3U row) and landscape (30 HP; it fits inside the row).

The same folder has a 42 HP panel for the original 7-inch Touch Display with a Pi 4 on its back. The screen sits on the front, only 0.7 mm proud, and fits inside the 3U row.

For a Pi with an ES-8 and no touchscreen, there's a 14 HP panel. It holds a Pi 4 or Pi 5 flat on its back, about 34 mm deep.
