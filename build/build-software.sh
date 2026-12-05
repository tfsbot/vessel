#!/bin/bash
# Builds Vessel's software for 64-bit Raspberry Pi OS: Rack (Vessel's fork, in rack/), the
# plugins in plugins.txt and the RackBridge plugin. Packs them as out/vessel-software.tar,
# which holds everything that goes under /opt/vessel in the image.
#
# Run it on Debian trixie for arm64, which is what Pi OS is built on:
#   on a Pi running Pi OS:        build/build-software.sh
#   in Docker on an arm64 host:   docker run --rm -v "$PWD:/src" -w /src debian:trixie build/build-software.sh --deps
#
#   --deps         install the build packages first (needs root, as in Docker)
#   --keep-going   leave out plugins that fail to build instead of stopping
#   SLUG ...       build only these plugins (for testing; not a complete build)
#
# Checkouts and object files are kept in work/ (or $WORK), so re-runs only rebuild what
# changed. BUILD_ID names the build (default: git describe of this repository).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORK="${WORK:-$ROOT/work}"
OUT="$ROOT/out"
RACK="$ROOT/rack"
JOBS="${JOBS:-$(nproc)}"

DEPS=0
KEEP_GOING=0
ONLY=()
for arg in "$@"; do
	case "$arg" in
		--deps) DEPS=1 ;;
		--keep-going) KEEP_GOING=1 ;;
		-*) echo "Unknown option $arg" >&2; exit 2 ;;
		*) ONLY+=("$arg") ;;
	esac
done
wanted() { [ ${#ONLY[@]} -eq 0 ] || [[ " ${ONLY[*]} " == *" $1 "* ]]; }
step() { printf '\n==> %s (%s)\n' "$*" "$(date +%T)"; }

if [ "$(uname -m)" != aarch64 ]; then
	echo "This builds for the Pi, so it has to run on 64-bit ARM (aarch64), not $(uname -m)." >&2
	exit 1
fi

if [ $DEPS = 1 ]; then
	step "Installing build packages"
	export DEBIAN_FRONTEND=noninteractive
	apt-get update -q
	apt-get install -y -q --no-install-recommends \
		build-essential ca-certificates git curl wget unzip zstd xxd jq file python3 \
		pkg-config cmake autoconf automake libtool autotools-dev \
		libx11-dev libglu1-mesa-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev \
		zlib1g-dev libasound2-dev libjack-jackd2-dev libpulse-dev
fi
# The checkout may belong to another user (e.g. when building in Docker)
git config --global --add safe.directory '*'

for tool in git make g++ jq zstd xxd cmake; do
	command -v "$tool" >/dev/null || { echo "Missing $tool; run with --deps or install the build packages." >&2; exit 1; }
done
if [ ! -f "$RACK/Makefile" ]; then
	echo "rack/ is empty: run  git submodule update --init --recursive" >&2
	exit 1
fi

BUILD_ID="${BUILD_ID:-$(git -C "$ROOT" describe --tags --always --dirty 2>/dev/null || date +%Y%m%d)}"
mkdir -p "$WORK" "$OUT"

# ---------------------------------------------------------------------------
# Rack's version comes from its latest v2.* tag. Without one, the version is empty and
# Rack refuses to load its own Core plugin ("No plugin version").
RACK_VERSION="$(git -C "$RACK" describe --tags --match 'v2.*' 2>/dev/null || true)"
if [ -z "$RACK_VERSION" ]; then
	# A shallow checkout (as on CI) has the tags but not the history that leads to them
	git -C "$RACK" fetch -q --tags --unshallow origin 2>/dev/null || git -C "$RACK" fetch -q --tags origin || true
	RACK_VERSION="$(git -C "$RACK" describe --tags --match 'v2.*' 2>/dev/null || true)"
fi
RACK_VERSION="${RACK_VERSION#v}"
if [ -z "$RACK_VERSION" ]; then
	echo "Rack has no v2.* release tag; its version can't be set." >&2
	exit 1
fi

step "Building Rack $RACK_VERSION"
# libsamplerate 0.1.9 ships a config.guess from before aarch64 Linux existed
if [ ! -d "$RACK/dep/libsamplerate-0.1.9" ]; then
	make -C "$RACK/dep" libsamplerate-0.1.9
fi
cp /usr/share/misc/config.guess /usr/share/misc/config.sub "$RACK/dep/libsamplerate-0.1.9/Cfg/"
make -C "$RACK" dep -j"$JOBS"
# The version is compiled into one file; make doesn't notice when only the flag changes
rm -f "$RACK/build/src/common.cpp.o"
make -C "$RACK" -j"$JOBS" RACK_VERSION="$RACK_VERSION"

STAGE="$WORK/stage"
rm -rf "$STAGE"
R="$STAGE/opt/vessel/rack"
P="$STAGE/opt/vessel/plugins"
mkdir -p "$R" "$P"
cp "$RACK/Rack" "$RACK/libRack.so" "$R/"
strip -s "$R/Rack" "$R/libRack.so"
cp -R "$RACK/res" "$RACK/translations" "$R/"
# The VCV logo may not be used in derivative works. Rack only uses it as an app icon on
# desktops, which Vessel doesn't show.
rm -f "$R/res/icon.png"
cp "$RACK/cacert.pem" "$RACK/Core.json" "$RACK/LICENSE.md" "$RACK/LICENSE-GPLv3.txt" "$RACK/LICENSE-dist.md" "$R/"

# ---------------------------------------------------------------------------
failed=()
build_plugin() {
	local slug=$1 url=$2 ref=$3
	local dir="$WORK/plugins/$slug"
	if [ ! -d "$dir/.git" ]; then
		git clone -q "$url" "$dir" || return 1
	fi
	git -C "$dir" fetch -q --tags origin || return 1
	git -C "$dir" fetch -q origin "$ref" 2>/dev/null || true
	git -C "$dir" checkout -q --force "$ref" || return 1
	git -C "$dir" submodule update -q --init --recursive || return 1
	# Embedded data files are built with xxd; drop any left over from a build without it
	find "$dir" -path '*/build/*' -name '*.bin.o' -delete
	rm -rf "$dir/dist"
	make -C "$dir" RACK_DIR="$RACK" -j"$JOBS" dist || return 1
	cp "$dir"/dist/*.vcvplugin "$P/" || return 1
}

while read -r slug url ref; do
	[[ -z "$slug" || "$slug" == \#* ]] && continue
	wanted "$slug" || continue
	step "Plugin $slug"
	if ! build_plugin "$slug" "$url" "$ref" < /dev/null; then
		failed+=("$slug")
		[ $KEEP_GOING = 1 ] || { echo "!! $slug failed to build" >&2; exit 1; }
	fi
done < "$ROOT/plugins.txt"

if wanted RackBridge; then
	step "Plugin RackBridge"
	mkdir -p "$WORK/rackbridge"
	cp -a "$ROOT/rackbridge/common" "$ROOT/rackbridge/vcv-receiver" "$WORK/rackbridge/"
	rm -rf "$WORK/rackbridge/vcv-receiver/dist"
	cp "$ROOT/rackbridge/LICENSE" "$WORK/rackbridge/vcv-receiver/LICENSE.txt"
	make -C "$WORK/rackbridge/vcv-receiver" RACK_DIR="$RACK" -j"$JOBS" dist
	cp "$WORK/rackbridge/vcv-receiver"/dist/*.vcvplugin "$P/"
fi

# ---------------------------------------------------------------------------
step "Packing"
# New users' first patch: the ES-8 module and the RackBridge receiver
RACKBRIDGE_VERSION="$(jq -r .version "$ROOT/rackbridge/vcv-receiver/plugin.json")"
mkdir -p "$WORK/template"
sed -e "s/@RACK_VERSION@/$RACK_VERSION/g" -e "s/@RACKBRIDGE_VERSION@/$RACKBRIDGE_VERSION/g" \
	"$ROOT/system/template-patch.json" > "$WORK/template/patch.json"
(cd "$WORK/template" && tar -c patch.json | zstd -q -f -o "$R/template.vcv")

echo "$BUILD_ID" > "$P/BUILD_ID"
cp "$ROOT/CREDITS.md" "$ROOT/LICENSE" "$STAGE/opt/vessel/"
{
	echo "Vessel build $BUILD_ID, Rack $RACK_VERSION"
	for f in "$P"/*.vcvplugin; do basename "$f"; done
} > "$OUT/vessel-software.txt"
tar -C "$STAGE" --owner=0 --group=0 --mode=go-w -cf "$OUT/vessel-software.tar" opt
cat "$OUT/vessel-software.txt"
echo "Wrote $OUT/vessel-software.tar"
if [ ${#failed[@]} -gt 0 ]; then
	echo "Left out because they failed to build: ${failed[*]}"
fi
