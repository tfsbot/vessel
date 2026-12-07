#!/bin/bash
# Runs inside the Pi OS image (in a chroot) while build/make-image.sh builds it: installs
# what Vessel needs and switches its services on. Vessel's files are already in place.
set -euxo pipefail
export DEBIAN_FRONTEND=noninteractive

apt-get update
# TigerVNC's X server (Rack's VNC screen) and its password tool, a minimal window manager,
# zenity (Rack's file dialogs), and the audio libraries Rack links to.
apt-get install -y --no-install-recommends \
	tigervnc-standalone-server tigervnc-tools matchbox-window-manager x11-utils zenity \
	libjack-jackd2-0 libpulse0
apt-get clean
rm -rf /var/lib/apt/lists/*

# Rack must find every library it needs. Rack looks for libRack.so in the folder it runs
# from (rpath "."), and vessel-rack starts it there, so check from that folder too.
if (cd /opt/vessel/rack && ldd ./Rack ./libRack.so) | grep "not found"; then
	echo "Rack is missing libraries" >&2
	exit 1
fi

chmod 755 /opt/vessel/bin/*

# Pi OS starts labwc with -m, so it runs this system list as well as each user's own
# ~/.config/labwc/autostart (Vessel's, from /etc/skel). Keep the background helpers
# (lxsession-xdg-autostart) but not the Pi OS desktop and taskbar: they would sit hidden
# behind the touch page using CPU and memory. Nor kanshi: vessel-screen turns the screen.
cat > /etc/xdg/labwc/autostart <<'EOF'
# Vessel: Pi OS's desktop (pcmanfm-pi), taskbar (wf-panel-pi) and kanshi are left out.
# See ~/.config/labwc/autostart for what Vessel starts.
/usr/bin/lxsession-xdg-autostart
EOF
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
