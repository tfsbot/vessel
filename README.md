# Vessel

**VCV Rack, living in your Eurorack case.**

![A Vessel panel with a 5-inch touchscreen in a two-row Eurorack case, among other modules and patch cables](hardware/eurorack-panel/in-case/case-landscape-wide.jpg)

Vessel turns a Raspberry Pi 5 (or a Pi 4) into a Eurorack instrument that runs [VCV Rack](https://vcvrack.com/):

- **Patch from your computer.** Rack runs on the Pi; you see and edit it over the network with a VNC viewer, without unscrewing anything from your case.
- **Play from a touchscreen.** You design a page of faders, knobs, buttons and XY pads, map them to any knob in your patch, and play them on a touchscreen mounted in the case.
- **Real voltages.** With an Expert Sleepers ES-8, Rack's cables go straight to jacks in your case: audio, CV, gates and clocks, in both directions.
- **MIDI and clock from Ableton Live.** The RackBridge Send plugin streams notes, tempo and transport from Ableton to the Pi over your network, sample-accurately.
- **Built to survive a gig.** It starts by itself when powered on, reloads your patch after a power cut, and restarts Rack if it ever crashes.

| 5-inch, portrait (24 HP) | 5-inch, landscape (30 HP) | Original 7-inch, with a Pi 4 (42 HP) |
|---|---|---|
| ![5-inch portrait panel in a case](hardware/eurorack-panel/in-case/case-portrait-hero.jpg) | ![5-inch landscape panel in a case](hardware/eurorack-panel/in-case/case-landscape-hero.jpg) | ![7-inch panel in a case](hardware/eurorack-panel/in-case/case-orig7-hero.jpg) |

These are renders of the [3D-printable panels](hardware/eurorack-panel/README.md), showing the Touch Panel page on each screen. The other modules are made-up stand-ins.

Vessel is free and open source. It's not made by or affiliated with VCV.

## Three ways to use it

You don't need everything. Start with just a Pi and add the rest when you want it:

| | You need | What you get |
|---|---|---|
| **Rack on a Pi** | A Pi | Patch over VNC from your computer, and hear it [in a browser](#no-audio-interface-listen-in-a-browser) (or a Pi 4's headphone jack). No case, no audio interface, no touchscreen. |
| **A Rack module in your case** | A Pi and an audio interface such as the ES-8 | Rack's cables reach the jacks in your case: audio, CV, gates and clocks. A prototyping module you program from your computer, on a [14 HP printed panel](hardware/eurorack-panel/README.md#no-screen) or anywhere in the case. |
| **The full instrument** | A Pi, an audio interface and a touchscreen | All of the above, plus a page of controls you design, on a touchscreen in your case. |

Without a touchscreen, there's no welcome page to read the VNC password from: turn on SSH in Imager and get it as described in [Patch over VNC](#patch-over-vnc).

---

## What you need

| | |
|---|---|
| **Raspberry Pi 5** | 4 GB or 8 GB. A **Raspberry Pi 4** with 4 GB or more also works, for smaller patches: it has about half the CPU. |
| **Power supply** | The official Raspberry Pi USB-C supply: 27 W (5 V / 5 A) for a Pi 5, 15 W (5.1 V / 3 A) for a Pi 4. Phone chargers aren't enough. To power the Pi from your case, see [docs/HARDWARE.md](docs/HARDWARE.md). |
| **microSD card** | 16 GB or larger, a fast one (A2) |
| **Audio interface** (optional) | An [Expert Sleepers ES-8](https://www.expert-sleepers.co.uk/es8.html), which has its own Rack module. Any class-compliant USB audio interface works through Rack's Audio modules; for CV it needs DC-coupled outputs. |
| **Touchscreen** (optional) | Raspberry Pi Touch Display 2 (5" or 7"), which Vessel turns landscape, or the original Raspberry Pi 7" Touch Display (800 × 480). |
| **A computer** | On the same network, with a VNC viewer such as [RealVNC Viewer](https://www.realvnc.com/en/connect/download/viewer/) (free). Ableton Live is optional. |

## Install

1. Install [Raspberry Pi Imager](https://www.raspberrypi.com/software/) on your computer.
2. Add Vessel to Imager's list. In Imager, open **App Options**, set **Content Repository** to a custom URL, and enter:
   ```
   https://github.com/tfsbot/vessel/releases/latest/download/os_list.json
   ```
   Use this list rather than downloading the `.img.xz` and choosing **Use custom**: Imager only offers its settings (user, Wi-Fi, SSH) for images from a list that says the image supports them, so with **Use custom** they're greyed out.
3. Choose your **Raspberry Pi 5** or **Raspberry Pi 4** as the device and **Vessel** as the operating system, then pick your SD card.
4. **When Imager asks to customize the OS, say yes**, and set:
   - **Hostname:** for example `vessel`. You'll connect to `vessel.local`.
   - **Username and password:** for the Pi itself.
   - **Wi-Fi:** your network and country. Not needed if you use an Ethernet cable, which is also more reliable for Ableton timing.
   - **SSH:** turn it on if you have no touchscreen: it's how you get the VNC password. Otherwise optional, for advanced settings.
5. Write the card, put it in the Pi, connect the ES-8 and the screen if you have them, and power it on.

The first start takes a few minutes. When it's ready, the touchscreen shows a welcome page with the Pi's address and a **VNC password**. No touchscreen? Get the password over SSH instead: see [Patch over VNC](#patch-over-vnc).

## Patch over VNC

1. Open your VNC viewer and connect to the address on the welcome page (for example `vessel.local`).
2. Enter the VNC password from the welcome page, or from `vessel-vnc-password --show` over SSH if you have no touchscreen.
3. You'll see Rack, full screen. Patch as usual.

**No touchscreen? Getting the password over SSH.** Your computer already has SSH: on Windows, open PowerShell; on a Mac or Linux, open Terminal. Then run this, with the username you chose in Imager and your Pi's name:

```
ssh USERNAME@vessel.local vessel-vnc-password --show
```

The first time, type `yes` to trust the Pi, then your Pi password. It prints the 8-character VNC password. If `vessel.local` isn't found, try the name without `.local`, or the Pi's IP address from your router's list of devices. If SSH says "connection refused", SSH wasn't turned on in Imager: write the card again with it on.

Rack's screen is drawn by the Pi's CPU, so keep it at the default 30 frames per second (**View → Frame rate**). Rack keeps running when you close the viewer.

To choose your own VNC password, connect with SSH and run `vessel-vnc-password`.

## The ES-8

New patches start with the **ES-8** module, which finds the ES-8 by itself:

- Its **8 inputs** go to the ES-8's 8 outputs.
- The ES-8's **4 inputs** come out of its 4 outputs.
- 10 V in Rack is 10 V at the jack.

The light is green while audio is flowing. If you unplug the ES-8 and plug it back in, the module reconnects.

Another interface? Use Rack's **Audio-8** or **Audio-16** module and pick the device from its menu.

## No audio interface? Listen in a browser

You can hear Rack on your computer or phone, over the network:

1. In Rack, add an **Audio 2** module (or use any Audio module). From its menu choose the **PulseAudio** driver and the **Vessel Listen (browser)** device.
2. In the same menu, set the **block size to 1024**. Smaller blocks drop out, even with an empty patch.
3. On your computer or phone, open `http://vessel.local:9081` and press **Listen**.

The sound arrives about a tenth of a second late. That's fine for hearing a patch, but not for playing in time with it. It carries audio only, not CV. A Pi 4 can also play through its own headphone jack: choose it from Audio 2's device list.

If the patch has a **Touch Panel** (next section), the Listen page shows its controls under the Listen button, so a phone or tablet can play the patch and hear it.

## Design the touchscreen

1. Add the **Touch Panel** module (RackBridge) to your patch. Use one per patch. The touchscreen switches from the welcome page to your touch page.
2. On the module's grid:

   | Do this | To |
   |---|---|
   | Double-click an empty cell | Add a fader there |
   | Right-click an empty cell | Add a fader, knob, button, toggle or XY pad there |
   | Drag a control | Move it |
   | Drag a selected control's corner | Resize it |
   | Right-click a control | Rename, map, change type or color, move to another page, duplicate, delete |
   | ◀ ▶ in the header | Switch pages, or add, rename or delete pages |

3. **Map a control:** right-click it, choose **Learn**, then turn any knob in the patch.
4. **Set the screen size:** right-click the module and choose **Screen → 1280 × 720 landscape (Touch Display 2)**, or **800 × 480 landscape** for the original 7" display.

The layout is saved with your patch. Phones and tablets can open the same page at `http://vessel.local:9080`.

## MIDI and clock from Ableton Live, and sound back (Windows)

1. Download **RackBridgeSend-vst3-windows.zip** from the [latest release](https://github.com/tfsbot/vessel/releases/latest).
2. Unzip it, and copy the **RackBridgeSend.vst3** folder to `C:\Program Files\Common Files\VST3\`.
3. Rescan plug-ins in Ableton (**Preferences → Plug-ins → Rescan**).
4. Put **RackBridge Send** on a MIDI track as its instrument.
5. Add **RackBridge Receiver** in Rack. New patches already have one. Its **LNK** light comes on within a second.
6. Open the plugin's window. With more than one Vessel on your network, choose this track's Vessel from the menu at the top left. Give each Vessel its own hostname in Raspberry Pi Imager so you can tell them apart.

The plugin window also shows the patch's **Touch Panel**, and every touch control is an automatable parameter in Live (**Touch 1**, **Touch 2**, …), so you can record and play back moves on your patch.

The Receiver gives you:
- Polyphonic V/OCT, gate, velocity and retrigger
- Pitch wheel, mod wheel and aftertouch
- A steady clock locked to Ableton's tempo, with run, bar and reset signals
- **Rack's sound back in Ableton:** patch audio into the Receiver's **RET L** and **RET R** inputs, and it plays on the RackBridge Send track, where you can mix and record it. It arrives about 50 ms late (the plugin's *Return delay*), so it suits recording and monitoring more than playing in time.

Timing tips and every option are in [rackbridge/README.md](rackbridge/README.md).

## Settings

| To | Do this |
|---|---|
| Change the VNC password | SSH in, run `vessel-vnc-password` |
| See the VNC password | SSH in, run `vessel-vnc-password --show`. It's also on the welcome page whenever no Touch Panel is in the patch. |
| Turn the touchscreen the other way | Add `SCREEN_ROTATE=270` to `~/.config/vessel/vessel.conf` (create it if needed), then reboot. The choices are explained in `/etc/vessel/vessel.conf`. |
| Change the VNC screen size | Copy the `VNC_RESOLUTION` line from `/etc/vessel/vessel.conf` to `~/.config/vessel/vessel.conf`, change it, then reboot |
| Turn off listening in a browser | Add `LISTEN_PORT=0` to `~/.config/vessel/vessel.conf`, then reboot |
| Look at logs | `~/.config/vessel/` and `~/.local/share/Rack2/log.txt` |

## Plugins

Vessel includes Rack's VCV Free modules and these open-source plugins:

- Audible Instruments
- Befaco
- Bogaudio
- Valley
- Impromptu
- JW-Modules
- Count Modula
- ML Modules
- MindMeld
- Voxglitch
- Geodesics
- Amalgamated Harmonics
- cf
- Bidoo
- HetrickCV
- Frozen Wasteland
- PackOne

Vessel's Rack has no Library menu and no VCV account login. The VCV Library has no builds for the Pi's processor, so it couldn't install anything there anyway. When a patch uses modules that aren't installed, Rack lists them. To add an open-source plugin, add it to [plugins.txt](plugins.txt) and build Vessel yourself ([docs/BUILDING.md](docs/BUILDING.md)). Commercial plugins only work once their developers release a Linux ARM64 build.

## Known issues

- Changing the ES-8 module's sample rate has, once, made Rack crash. If it happens, Rack restarts by itself within a few seconds with your patch.
- Over Wi-Fi, RackBridge timing depends on your network; use Ethernet for tight timing.
- If you turn on VNC in `raspi-config`, Pi OS's own VNC server takes the port that Rack's screen uses. Leave it off.

## Credits and license

Vessel stands on VCV Rack and the work of many plugin developers. See [CREDITS.md](CREDITS.md).

Vessel is free to share, but don't sell it or anything that includes it: Rack's and most plugins' graphics are licensed for non-commercial use only. "VCV" and the VCV logo are trademarks of VCV.
