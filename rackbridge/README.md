# RackBridge

Part of [Vessel](../README.md). Sends MIDI and sample-accurate tempo and transport from Ableton Live (Windows) to VCV Rack on the Pi over your network, and turns the Pi's touchscreen into a control surface for your patch.

- **RackBridge Send** — VST3 instrument for Ableton. One UDP packet per audio block, every MIDI event stamped with its sample offset, plus tempo, play state and beat position. Its window shows the patch's Touch Panel, and every touch control is an automatable parameter in Live.
- **RackBridge Receiver** — VCV Rack module (12HP). Polyphonic V/OCT, gate, velocity and retrigger, wheels, and a clock generated locally from Ableton's transport, with phase locking, so it stays steady when packets arrive in bursts.

- **Touch Panel**: a VCV Rack module (40HP) where you design the touchscreen page. You add, remove, drag and resize faders, knobs, buttons, toggles and XY pads on a grid, map each one to any knob, button or switch in the patch, and organize them into pages. The module serves the page to the Pi's touchscreen, and the layout is saved with the patch.

RackBridge Send finds Vessels automatically (LAN broadcast), and lets you pick one when there are several. No MIDI drivers or network-MIDI setup needed.

---

## Install

Vessel includes the modules. For Ableton, install the VST3 as described in the [Vessel README](../README.md#midi-and-clock-from-ableton-live-windows).

To build the module for another Rack install: `make -C vcv-receiver RACK_DIR=/path/to/Rack-SDK install` (the protocol headers in `common/` are shared with the VST3).

## Use it

1. In Ableton, drop **RackBridge Send** on a MIDI track as its instrument. It plays whatever Rack sends back (see [Sound back to Ableton](#sound-back-to-ableton)), and is silent otherwise.
2. In Rack, add **RackBridge Receiver**. Make sure **STREAM** matches the plugin's *Stream* parameter (default 1).
3. Within about a second, the green **LNK** light turns on. The plugin's *Linked* parameter shows 1, and the light next to the Vessel's name in the plugin window turns green.
4. Arm the track (or set Monitor to *In*) to play live, or play clips.

## The plugin window

Open RackBridge Send's window in Live (the button at the top of the device that shows its plug-in window):

- **Vessel menu** (top left): every Vessel with a Receiver on this stream that answered. Pick the one this track plays. The choice is saved with the Live set. If only one Vessel answers and none is chosen yet, the plugin uses that one by itself.
  - Vessels are told apart by hostname and address. Every Vessel is called `vessel` until you rename it, so if you have more than one, give each its own hostname in Raspberry Pi Imager.
  - If the chosen Vessel isn't answering, the plugin says so and sends nothing. It never switches to another one by itself.
  - The address follows the hostname: if the Pi gets a new address from your router, the plugin finds it again.
- **Stream** and **Return delay**: the same as the plugin's parameters.
- **Touch area**: the patch's Touch Panel, with the same controls and pages as the Pi's touchscreen. Moving a control here moves it in Rack and on the Pi's screen, and the other way round. The number in each control's corner is its parameter in Live (see below).

The window needs a Touch Panel module in the patch. Without one it says how to add it.

## Automating touch controls

RackBridge Send has 96 parameters for the Touch Panel: **Touch 1** to **Touch 48**, and **Touch 1 Y** to **Touch 48 Y** for the second axis of XY pads. Touch *N* is the control numbered *N* in the window (its slot in the Touch Panel). Moving a control doesn't change its number, so an automation lane stays with its control.

- **Record automation** like any plugin knob: arm automation recording in Live and move controls in the plugin window, or move them in Live's device view.
- **Touches on the Pi's screen** move Live's parameter too, so you can see them. Whether Live records them depends on Live: it records changes made in the plugin window and in Live, not always ones that come from the plugin itself.
- **When the plugin connects**, Live's parameters take Rack's current values. A new plugin, or a Live set opened later, never resets the patch's knobs to the plugin's defaults.
- **Automation plays into Rack**: a parameter only moves the Rack knob mapped to that control. Controls with nothing mapped do nothing.
- **If you delete a control and add another**, the new one can take the free slot and with it the old control's automation lane. Check the number in the corner.

To see the touch parameters in Live's device view, click **Configure** on the device and move controls in the plugin window.

For more than one track, give each plugin its own Stream number (1–16) and add one Receiver per stream. Each stream uses UDP port `47000 + stream − 1`.

**If it doesn't link:** your PC might have several network adapters (VPN, Hyper-V, etc.), and the broadcast goes out the wrong one. Set the plugin's *Manual IP 1–4* parameters to the Pi's address, e.g. 192 / 168 / 1 / 50. A manual address wins over the Vessel menu. Setting them all to 0 switches back to auto-discovery.

## Touch Panel (designing the touch page)

Add **Touch Panel** to your patch (one per patch). The big grid is a scaled preview of the touchscreen.

| Do this | to |
|---|---|
| Double-click an empty cell | add a fader there |
| Right-click an empty cell | add a fader, knob, button, toggle or XY pad there |
| Drag a control | move it (it snaps to the grid and won't overlap others) |
| Drag a selected control's bottom-right corner | resize it |
| Right-click a control | rename, map, change type or color, move to another page, duplicate, delete |
| Select a control and press Delete | remove it |
| ◀ ▶ in the header, or click the page name | switch, add, rename, reorder or delete pages |
| Right-click the module | screen size and orientation, grid columns and rows, server port, touch-page URL |

**Mapping:** right-click a control and choose **Learn**, then click or turn any knob, button or switch on any module. You can also use **Choose parameter**, which lists every module in the patch and its parameters. XY pads map two parameters: X and Y. Mapped knobs in Rack get a colored dot in the control's color, just like MIDI-Map. A blank label means the parameter's name is shown.

On the touchscreen:
- **Faders** jump to your finger.
- **Knobs** turn with a vertical or horizontal drag.
- **Buttons** are momentary: held = max, released = min.
- **Toggles** flip between min and max.
- **XY pads** set both parameters at once.

Multitouch works, so you can move several controls at the same time. Values and their display text (Hz, %, etc.) come back from Rack live, so the page always matches the patch. If more than one page exists, page tabs appear at the bottom.

You can also open the page from a phone or tablet at `http://<pi-ip>:9080`; several screens can be connected at once.

## Receiver panel

| Control | |
|---|---|
| STREAM | 1–16, must match the plugin |
| CHAN | MIDI channel filter, 0 = omni |
| POLY | polyphony channels on V/OCT, GATE, VEL, RTRG (1–16) |
| PPQN | clock resolution: 1, 2, 4, 8, 12, 16, **24**, 48, 96 |
| DELAY | jitter buffer, 0–30 ms (see below) |

| Output | |
|---|---|
| V/OCT, GATE, VEL, RTRG | polyphonic. C4 = 0 V, gate 10 V, velocity 0–10 V, RTRG = trigger on every note-on |
| PW / MW / AFT | pitch wheel ±5 V, mod wheel 0–10 V, channel aftertouch 0–10 V |
| BPM | VCV standard: 0 V = 120 BPM, +1 V per doubling |
| RUN | 10 V while Ableton is playing |
| CLK | clock at the selected PPQN; runs only while playing, like MIDI clock |
| BAR | trigger on every downbeat (follows Ableton's time signature) |
| RST | trigger on play, loop wrap and relocate, at the same sample as the first clock |

| Input | |
|---|---|
| RET L, RET R | audio sent back to the plugin's track in Ableton. ±10 V is full scale, as in Rack's Audio modules. With only RET L patched, it goes to both sides. The blue **TO LIVE** light is on while audio is being sent. |

Sustain pedal (CC64) and All Notes Off are handled. If the link drops for 1 s, all gates close.

## Sound back to Ableton

Patch audio into the Receiver's **RET L** and **RET R** inputs. The RackBridge Send plugin on the same stream plays it on its track, so you can mix it, add effects and record it in Ableton. Nothing else to set up: it goes back over the same link.

- **Delay:** the plugin waits *Return delay* (default 50 ms) before playing, so late packets still arrive in time. Lower it on a wired network; raise it if you hear dropouts on Wi-Fi. Its *Return playing* parameter shows 1 while sound is coming in.
- **Clocks:** Rack's audio interface and your PC's run at slightly different speeds. The plugin follows the difference by resampling very slightly, so the sound neither drifts away nor clicks. It also converts between sample rates (for example 48 kHz in Rack, 44.1 kHz in Ableton).
- **Bandwidth:** about 1.6 Mbit/s per stream (16-bit stereo).
- **Lost packets** play as a short silence.

With no audio interface on the Pi at all, Rack still needs something to keep time: choose the **Vessel Listen (browser)** output in an Audio module (see the [Vessel README](../README.md#no-audio-interface-listen-in-a-browser)).

## Latency tuning

- **Use Ethernet for the Pi if you can.** Wi-Fi usually adds 2–20 ms of random jitter. If you must use Wi-Fi, turn off power saving: `sudo iw wlan0 set power_save off`. That alone makes a large difference.
- **DELAY = 0** is the lowest latency: events play as soon as they arrive, and their spacing inside each block is kept. Timing jitter then roughly equals network jitter plus one Rack audio block.
- **DELAY = a few ms** buys rock-solid timing. Every event is scheduled a fixed time after its Ableton timestamp, so jitter smaller than DELAY disappears. Roughly 3–6 ms on Ethernet and 15–25 ms on Wi-Fi.
- The clock is phase-locked and smoothed either way. DELAY mainly tightens note timing.
- Use a small Rack audio block size on the ES-8 (64–128) if the Pi can keep up without crackling.
- To line up the Rack audio coming back into Ableton, use a **negative Track Delay** on the MIDI track that hosts the plugin. That makes Ableton send the notes earlier.

Simulated timing (44.1 kHz Ableton, 48 kHz Rack, 128-frame Rack blocks, 128 BPM, 30 ppm clock drift between machines):

| network jitter | DELAY | note latency spread | clock interval error |
|---|---|---|---|
| 0.5 ms | 0 | 2.9 ms | ±0.17 ms |
| 0.5 ms | 5 ms | 0.18 ms | ±0.03 ms |
| 4 ms | 5 ms | 2.6 ms | ±0.2 ms |
| 15 ms (bad Wi-Fi) | 20 ms | 8.9 ms | ±0.7 ms |

## Rebuilding the VST3

You need [DPF](https://github.com/DISTRHO/DPF). On Linux, cross-compile with MinGW:

```bash
git clone --recursive https://github.com/DISTRHO/DPF dpf
cd vst-sender
make DPF_PATH=../dpf WINDOWS=true CC=x86_64-w64-mingw32-gcc-posix CXX=x86_64-w64-mingw32-g++-posix
```

On Windows, use MSYS2/MinGW with the same Makefile, minus the cross-compiler names.

## Protocol

See `common/RackBridgeProtocol.hpp`. The sender sends one DATA packet per host block, containing its running frame counter, sample rate, tempo, quarter-note position, play state and the MIDI events with their frame offsets. The receiver maps the two clocks using the minimum one-way offset over a 2 s sliding window. That mapping follows clock drift and ignores late packets.

## Notes

- Ableton doesn't host VST MIDI effects, so this is an instrument with a silent output.
- SysEx isn't forwarded.
- The modules also build on macOS and Linux x64. Windows Rack builds link `ws2_32`. Touch Panel's built-in web server is POSIX-only, so on Windows the editor still works but nothing is served.
