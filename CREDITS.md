# Credits and licenses

Vessel is free and open source. It packages other people's work, and every piece keeps its
own license. You can share Vessel freely. **Don't sell it or anything that includes it**:
the graphics of Rack and of most plugins below may only be used non-commercially (see
"Artwork" below).

## VCV Rack

Vessel runs [VCV Rack](https://vcvrack.com/) Free, copyright © VCV, under the
[GNU GPL v3](https://www.gnu.org/licenses/gpl-3.0.html). Vessel uses a modified version
(branch `pi-vessel` of [tfsbot/Rack](https://github.com/tfsbot/Rack), included here as
`rack/`). The changes are:

- **Startup:** fullscreen startup, and skipping the crash dialog after a power cut.
- **Crash handling:** the fatal-signal handler no longer hangs.
- **Remote control service:** a remote control service for the touch page.
- **ES-8 module:** an ES-8 module in Core.
- **Cursor lock off by default:** dragged knobs didn't turn over VNC or on a touchscreen.
- **No VCV Library:** the Library menu, VCV account login, plugin and Rack update checks,
  and the links to the VCV Library are removed, because the Library has no builds for the
  Pi.

"VCV" and the VCV logo are trademarks of VCV. Vessel is not made or endorsed by VCV.
Rack's own license summary, including its third-party libraries, is in
`/opt/vessel/rack/LICENSE.md` and `LICENSE-dist.md` on the Pi.

## Plugins

Built from source at the commits listed in [plugins.txt](plugins.txt). Each plugin's
license files are installed with it (in `~/.local/share/Rack2/plugins-lin-arm64/<plugin>/`).

| Plugin | Author | Code license | Source |
|---|---|---|---|
| VCV Free (Fundamental) | VCV | GPL-3.0-or-later | [VCVRack/Fundamental](https://github.com/VCVRack/Fundamental) |
| Audible Instruments | VCV (Mutable Instruments designs) | GPL-3.0-or-later | [VCVRack/AudibleInstruments](https://github.com/VCVRack/AudibleInstruments) |
| Befaco | VCV, Ewan Hemingway | GPL-3.0-or-later | [VCVRack/Befaco](https://github.com/VCVRack/Befaco) |
| Bogaudio | Matt Demanett | GPL-3.0-or-later | [bogaudio/BogaudioModules](https://github.com/bogaudio/BogaudioModules) |
| Valley | Valley Audio | GPL-3.0-or-later | [ValleyAudio/ValleyRackFree](https://github.com/ValleyAudio/ValleyRackFree) |
| Impromptu | Marc Boulé | GPL-3.0-or-later | [MarcBoule/ImpromptuModular](https://github.com/MarcBoule/ImpromptuModular) |
| JW-Modules | Jeremy Wentworth | BSD-3-Clause | [jeremywen/JW-Modules](https://github.com/jeremywen/JW-Modules) |
| Count Modula | Adam Verspaget | GPL-3.0-only | [countmodula/VCVRackPlugins](https://github.com/countmodula/VCVRackPlugins) |
| ML Modules | Martin Lueders | BSD-3-Clause | [martin-lueders/ML_modules](https://github.com/martin-lueders/ML_modules) |
| MindMeld | Steve Baker, Marc Boulé | GPL-3.0-or-later | [MarcBoule/MindMeldModular](https://github.com/MarcBoule/MindMeldModular) |
| Voxglitch | Bret Truchan | GPL-3.0-or-later | [clone45/voxglitch](https://github.com/clone45/voxglitch) |
| Geodesics | Pyer, Marc Boulé | GPL-3.0-only | [MarcBoule/Geodesics](https://github.com/MarcBoule/Geodesics) |
| Amalgamated Harmonics | John Hoar | BSD-3-Clause | [jhoar/AmalgamatedHarmonics](https://github.com/jhoar/AmalgamatedHarmonics) |
| cf | Clément Foulc | BSD-3-Clause | [cfoulc/cf](https://github.com/cfoulc/cf) |
| Bidoo | Sébastien Bouffier | GPL-3.0-or-later | [sebastien-bouffier/Bidoo](https://github.com/sebastien-bouffier/Bidoo) |
| HetrickCV | Michael Hetrick | CC0-1.0 | [mhetrick/hetrickcv](https://github.com/mhetrick/hetrickcv) |
| Frozen Wasteland | Eric Sterling | GPL-3.0-only | [almostEric/FrozenWasteland](https://github.com/almostEric/FrozenWasteland) |
| PackOne | Benjamin Dill | GPL-3.0-or-later | [stoermelder/vcvrack-packone](https://github.com/stoermelder/vcvrack-packone) |

### Artwork

The knob, jack and switch graphics from Rack's component library (used by most plugins)
are © VCV under [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/). The
visual design of Rack's Core modules and of VCV Free is © VCV under
[CC BY-NC-ND 4.0](https://creativecommons.org/licenses/by-nc-nd/4.0/).

The panel graphics of these plugins are also licensed for non-commercial use only, under
CC BY-NC, BY-NC-SA or BY-NC-ND (see each plugin's license file):

- Audible Instruments
- Befaco
- Bidoo
- Count Modula
- Frozen Wasteland
- Geodesics
- Impromptu
- MindMeld
- PackOne
- Valley
- Voxglitch

## Vessel's own parts

- **Image scripts and system files** (`build/`, `system/`): GPL-3.0-or-later, see [LICENSE](LICENSE).
- **RackBridge** (the Receiver and Touch Panel modules and the RackBridge Send VST3): ISC, see [rackbridge/LICENSE](rackbridge/LICENSE).
  The VST3 is built with [DPF](https://github.com/DISTRHO/DPF) (ISC).
- **The SD card image** is built on [Raspberry Pi OS](https://www.raspberrypi.com/software/). Its packages keep their own licenses (`/usr/share/doc/*/copyright` on the Pi).

## Source code

Everything needed to rebuild Vessel is in this repository, pinned to exact versions:

- Rack is in `rack/`.
- The plugins are in `plugins.txt`.
- The build scripts are in `build/`.

[docs/BUILDING.md](docs/BUILDING.md) explains how to build it yourself.
