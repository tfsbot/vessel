#!/bin/bash
# Runs inside the Pi OS image (in a chroot) while build/make-image.sh builds it: installs
# what Vessel needs and switches its services on. Vessel's files are already in place.
set -euxo pipefail
export DEBIAN_FRONTEND=noninteractive

apt-get update
# An old Raspberry Pi add-on for Chromium, no longer offered by Raspberry Pi's package source,
# owns files that Debian's chromium package also installs, so the install below would fail.
if dpkg -s rpi-chromium-mods >/dev/null 2>&1; then
	apt-get purge -y rpi-chromium-mods
fi
# TigerVNC's X server (Rack's VNC screen) and its password tool, a minimal window manager,
# zenity (Rack's file dialogs), the audio libraries Rack links to, and Chromium for the
# touchscreen's pages (the Pi OS image Vessel starts from has none installed).
apt-get install -y --no-install-recommends \
	tigervnc-standalone-server tigervnc-tools matchbox-window-manager x11-utils zenity \
	libjack-jackd2-0 libpulse0 chromium
command -v chromium >/dev/null
apt-get clean
rm -rf /var/lib/apt/lists/*

# Rack must find every library it needs. Rack looks for libRack.so in the folder it runs
# from (rpath "."), and vessel-rack starts it there, so check from that folder too.
if (cd /opt/vessel/rack && ldd ./Rack ./libRack.so) | grep "not found"; then
	echo "Rack is missing libraries" >&2
	exit 1
fi

chmod 755 /opt/vessel/bin/*

# The desktop session's startup list. Pi OS starts labwc with -m, so it runs this system list
# and then each user's own ~/.config/labwc/autostart, if there is one. Vessel's programs go
# here rather than in /etc/skel: Imager's settings rename the image's existing user instead
# of creating a new one, so /etc/skel is never copied to that user's home folder.
# Keep the background helpers (lxsession-xdg-autostart) but not the Pi OS desktop and
# taskbar: they would sit hidden behind the touch page using CPU and memory. Nor kanshi:
# vessel-screen turns the screen. vessel-rack, vessel-touch and vessel-listen each run only
# once, so a user list that starts them too does no harm.
cat > /etc/xdg/labwc/autostart <<'EOF2'
# Vessel: Pi OS's desktop (pcmanfm-pi), taskbar (wf-panel-pi) and kanshi are left out.
/usr/bin/lxsession-xdg-autostart
# The touchscreen shows the Touch Panel page, and Rack runs on its own screen that only VNC
# can see. vessel-screen turns the touchscreen first, so it runs before the others.
/opt/vessel/bin/vessel-screen
/opt/vessel/bin/vessel-rack &
/opt/vessel/bin/vessel-touch &
/opt/vessel/bin/vessel-listen &
EOF2
ln -sf /opt/vessel/bin/vessel-vnc-password /usr/local/bin/vessel-vnc-password

systemctl enable vessel-cpu-performance.service
# Pi OS's own VNC server (wayvnc) shows the touchscreen and would take port 5900
systemctl disable wayvnc.service || true

# Default network name; Raspberry Pi Imager's settings replace it
echo vessel > /etc/hostname
sed -i 's/\braspberrypi\b/vessel/g' /etc/hosts

# Record what this image is
cat > /etc/vessel/build-info <<EOF
VESSEL_BUILD=$(cat /opt/vessel/plugins/BUILD_ID)
BUILT=$(date -u +%Y-%m-%dT%H:%MZ)
EOF
