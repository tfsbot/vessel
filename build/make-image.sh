#!/bin/bash
# Builds the Vessel SD card image: Raspberry Pi OS (64-bit, with desktop) with Vessel added.
#
#   sudo build/make-image.sh [VERSION]
#
# Needs root and a 64-bit ARM Linux machine (a Raspberry Pi 5, or GitHub's ARM runners), the
# tools xz, parted, e2fsprogs, curl and python3, about 12 GB of free disk, and
# out/vessel-software.tar from build/build-software.sh.
#
# Writes to out/:
#   vessel-VERSION.img.xz         the image (flash it with Raspberry Pi Imager)
#   vessel-VERSION.img.xz.sha256
#   os_list.json                  lets Raspberry Pi Imager list Vessel (see docs/BUILDING.md)
#
# Env: IMAGE_URL_BASE  where the image and icon will be downloadable from, for os_list.json
#                      (default: this version's GitHub release)
#      EXTRA_MB        space added to the root partition (default 1536)
#      DELETE_BASE=1   delete the downloaded Pi OS image once unpacked (saves disk on CI)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
source "$ROOT/build/base-image.conf"
VERSION="${1:-dev}"
OUT="$ROOT/out"
CACHE="${CACHE:-$ROOT/cache}"
WORK="$ROOT/work/image"
SOFTWARE="$OUT/vessel-software.tar"
EXTRA_MB="${EXTRA_MB:-1536}"
IMAGE_URL_BASE="${IMAGE_URL_BASE:-https://github.com/tfsbot/vessel/releases/download/$VERSION}"
NAME="vessel-$VERSION"
IMG="$WORK/$NAME.img"
MNT="$WORK/root"

step() { printf '\n==> %s (%s)\n' "$*" "$(date +%T)"; }

if [ "$(id -u)" != 0 ]; then
	echo "Run this as root (sudo): it mounts the image." >&2
	exit 1
fi
if [ "$(uname -m)" != aarch64 ]; then
	echo "Run this on 64-bit ARM Linux (aarch64): it runs programs inside the Pi OS image." >&2
	exit 1
fi
for tool in xz parted losetup e2fsck resize2fs sha256sum curl python3 chroot; do
	command -v "$tool" >/dev/null || { echo "Missing $tool" >&2; exit 1; }
done
if [ ! -f "$SOFTWARE" ]; then
	echo "Missing $SOFTWARE: run build/build-software.sh first." >&2
	exit 1
fi

LOOP=""
cleanup() {
	local -
	set +e
	if [ -e "$MNT/etc/resolv.conf.vessel-orig" ] || [ -L "$MNT/etc/resolv.conf.vessel-orig" ]; then
		mv -f "$MNT/etc/resolv.conf.vessel-orig" "$MNT/etc/resolv.conf"
	elif [ -f "$MNT/etc/resolv.conf.vessel-none" ]; then
		rm -f "$MNT/etc/resolv.conf" "$MNT/etc/resolv.conf.vessel-none"
	fi
	rm -f "$MNT/usr/sbin/policy-rc.d"
	for m in dev/pts dev proc sys boot/firmware; do
		mountpoint -q "$MNT/$m" && umount "$MNT/$m"
	done
	mountpoint -q "$MNT" && umount "$MNT"
	[ -n "$LOOP" ] && losetup -d "$LOOP"
}
trap cleanup EXIT

step "Getting Raspberry Pi OS"
mkdir -p "$CACHE" "$WORK" "$OUT" "$MNT"
BASE="$CACHE/$(basename "$BASE_URL")"
if [ ! -f "$BASE" ]; then
	curl -fL --retry 3 -o "$BASE.part" "$BASE_URL"
	mv "$BASE.part" "$BASE"
fi
xz -dc -T0 "$BASE" > "$IMG"
echo "$BASE_EXTRACT_SHA256  $IMG" | sha256sum -c -
[ "${DELETE_BASE:-0}" = 1 ] && rm -f "$BASE"

step "Making room for Vessel (+$EXTRA_MB MB)"
truncate -s "+${EXTRA_MB}M" "$IMG"
parted -s "$IMG" resizepart 2 100%
LOOP="$(losetup -fP --show "$IMG")"
e2fsck -pf "${LOOP}p2" || [ $? -le 1 ]
resize2fs "${LOOP}p2"

mount "${LOOP}p2" "$MNT"
mount "${LOOP}p1" "$MNT/boot/firmware"
mount --bind /dev "$MNT/dev"
mount --bind /dev/pts "$MNT/dev/pts"
mount -t proc proc "$MNT/proc"
mount -t sysfs sysfs "$MNT/sys"
# Network for apt inside the image, and no services starting while installing packages
if [ -e "$MNT/etc/resolv.conf" ] || [ -L "$MNT/etc/resolv.conf" ]; then
	mv "$MNT/etc/resolv.conf" "$MNT/etc/resolv.conf.vessel-orig"
else
	touch "$MNT/etc/resolv.conf.vessel-none"
fi
cp -L /etc/resolv.conf "$MNT/etc/resolv.conf"
printf '#!/bin/sh\nexit 101\n' > "$MNT/usr/sbin/policy-rc.d"
chmod 755 "$MNT/usr/sbin/policy-rc.d"

step "Adding Vessel"
tar -xf "$SOFTWARE" -C "$MNT" --no-same-owner --no-overwrite-dir
# System files. --no-overwrite-dir keeps the image's own directories (/etc, /opt) as they are.
tar -C "$ROOT/system/rootfs" -c --owner=0 --group=0 --mode=go-w etc opt |
	tar -C "$MNT" -x --no-overwrite-dir
cp "$ROOT/system/customize.sh" "$MNT/tmp/vessel-customize.sh"
chroot "$MNT" /bin/bash /tmp/vessel-customize.sh
rm -f "$MNT/tmp/vessel-customize.sh"
cat "$MNT/etc/vessel/build-info"

step "Closing the image"
cleanup
LOOP=""
trap - EXIT
# Check the file system once more now that it's unmounted
LOOP="$(losetup -fP --show "$IMG")"
e2fsck -pf "${LOOP}p2" || [ $? -le 1 ]
losetup -d "$LOOP"
LOOP=""

step "Compressing"
EXTRACT_SIZE=$(stat -c %s "$IMG")
EXTRACT_SHA256=$(sha256sum "$IMG" | cut -d' ' -f1)
xz -T0 -6 -c "$IMG" > "$OUT/$NAME.img.xz"
rm -f "$IMG"
DOWNLOAD_SIZE=$(stat -c %s "$OUT/$NAME.img.xz")
DOWNLOAD_SHA256=$(sha256sum "$OUT/$NAME.img.xz" | cut -d' ' -f1)
echo "$DOWNLOAD_SHA256  $NAME.img.xz" > "$OUT/$NAME.img.xz.sha256"

# Raspberry Pi Imager's list format (the same as its own os_list_imagingutility_v4.json).
# init_format "cloudinit-rpi" makes Imager's settings (user, Wi-Fi, SSH, hostname) work.
python3 - "$OUT/os_list.json" <<EOF
import json, sys
entry = {
    "name": "Vessel",
    "description": "VCV Rack in your Eurorack: touchscreen controls, VNC patching, ES-8 audio and CV, and MIDI from Ableton. For Raspberry Pi 5 or 4.",
    "icon": "$IMAGE_URL_BASE/vessel-icon.png",
    "url": "$IMAGE_URL_BASE/$NAME.img.xz",
    "extract_size": $EXTRACT_SIZE,
    "extract_sha256": "$EXTRACT_SHA256",
    "image_download_size": $DOWNLOAD_SIZE,
    "image_download_sha256": "$DOWNLOAD_SHA256",
    "release_date": "$(date -u +%Y-%m-%d)",
    "init_format": "cloudinit-rpi",
    "devices": ["pi5-64bit", "pi4-64bit"],
}
json.dump({"os_list": [entry]}, open(sys.argv[1], "w"), indent=2)
EOF
ls -la "$OUT"
