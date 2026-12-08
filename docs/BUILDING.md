# Building Vessel

Vessel's build has three parts:

| Script | Makes | Runs on |
|---|---|---|
| `build/build-software.sh` | Rack, the plugins in `plugins.txt`, and RackBridge, packed as `out/vessel-software.tar` | Debian trixie arm64: a Pi running Pi OS, or Docker on any arm64 machine |
| `build/make-image.sh` | The SD card image `out/vessel-VERSION.img.xz` and `out/os_list.json` for Raspberry Pi Imager | arm64 Linux, as root |
| `build/build-vst.sh` | The RackBridge Send VST3 for Windows, `out/RackBridgeSend-vst3-windows.zip` | Debian/Ubuntu (any processor), using MinGW |

GitHub Actions runs all three (`.github/workflows/build.yml`), on GitHub's arm64 runners.

## Get the source

```bash
git clone --recursive https://github.com/tfsbot/vessel.git
cd vessel
```

Rack (Vessel's fork) is in `rack/`, as a git submodule. To change Rack, work in the fork
([tfsbot/Rack](https://github.com/tfsbot/Rack), branch `pi-vessel`), then update the submodule here.

## Build on a Raspberry Pi

On a Pi 5 running 64-bit Pi OS (Trixie). Building everything takes about 2 hours.

```bash
sudo build/build-software.sh --deps     # installs the build packages, then builds
sudo build/make-image.sh dev
```

Or, without installing the build packages on the Pi:

```bash
docker run --rm -v "$PWD:/src" -w /src debian:trixie bash build/build-software.sh --deps
sudo build/make-image.sh dev
```

To try a change quickly, build only some plugins:

```bash
build/build-software.sh RackBridge Fundamental
```

Then copy `out/vessel-software.tar` to a Pi that already runs Vessel, and unpack it:

```bash
sudo tar -xf vessel-software.tar -C / --no-same-owner
```

The Pi picks up the new plugins the next time Rack starts.

## Release

1. Update the version:
   - Check that `plugins.txt` and the `rack/` submodule point where you want.
   - Bump `rackbridge/vcv-receiver/plugin.json` if RackBridge changed.
2. Tag and push:
   ```bash
   git tag v0.1.0
   git push origin v0.1.0
   ```
3. GitHub Actions builds everything and creates a **draft release** with these files:
   - the image
   - its checksum
   - `os_list.json`
   - the icon
   - the VST3 zip
4. Try the image on a Pi, then publish the release.

Raspberry Pi Imager users point their Content Repository at
`https://github.com/tfsbot/vessel/releases/latest/download/os_list.json`. That URL always
points to the latest published release. It only works once the repository is public.

To test a build without making a release, run the workflow by hand (**Actions → Build
Vessel → Run workflow**). It creates a draft pre-release called `dev-N`.

## Updating the base Raspberry Pi OS

`build/base-image.conf` pins the Pi OS image Vessel is built on. To move to a newer one,
copy `url` and `extract_sha256` from the "Raspberry Pi OS (64-bit)" entry in
<https://downloads.raspberrypi.com/os_list_imagingutility_v4.json>.

## What the image changes in Pi OS

Everything Vessel adds to Pi OS is in `system/`. `system/rootfs/` is copied into the image
as is, and `system/customize.sh` runs inside the image:

| Change | Files |
|---|---|
| Rack, the plugins, and the Vessel scripts | `/opt/vessel` (the scripts are in `/opt/vessel/bin`) |
| Settings | `/etc/vessel/vessel.conf` |
| The desktop session runs `vessel-screen`, `vessel-rack` (Rack on a VNC-only TigerVNC screen), `vessel-touch` (the touch page in a full-screen browser) and `vessel-listen` (streams the Vessel Listen output to browsers) | `/etc/xdg/labwc/autostart`, written by `customize.sh`. Not `/etc/skel`: Imager's settings rename the image's existing user, so a new home folder is never made from it |
| Pi OS's desktop, taskbar and kanshi don't start | the same list |
| A portrait touchscreen (Touch Display 2) is turned landscape; `SCREEN_ROTATE` overrides it | `/opt/vessel/bin/vessel-screen` |
| Rack defaults: no cursor lock, one engine thread, 30 frames per second, copied in by `vessel-rack` if the user has no Rack settings yet | `/opt/vessel/share/rack-settings.json` |
| A virtual output, "Vessel Listen (browser)", that Rack's Audio modules can choose | `/etc/pipewire/pipewire.conf.d/50-vessel-listen.conf` |
| Realtime audio limits | `/etc/security/limits.d/95-vessel-audio.conf` |
| CPU at full speed | `vessel-cpu-performance.service` |
| Wi-Fi power saving off | `/etc/NetworkManager/conf.d/50-vessel-wifi-powersave.conf` |
| PipeWire leaves the ES-8 alone | `/etc/wireplumber/wireplumber.conf.d/50-vessel-es8.conf` |
| Pi OS's own VNC server (wayvnc) disabled | |
| Default hostname `vessel` | |
