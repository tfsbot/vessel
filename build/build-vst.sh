#!/bin/bash
# Builds the RackBridge Send VST3 plugin for Windows (64-bit), cross-compiling on Linux
# with MinGW. Ableton loads it on the computer that sends MIDI to Vessel.
#
#   build/build-vst.sh [--deps]     --deps installs the compilers first (Debian/Ubuntu, uses sudo)
#
# Output: out/RackBridgeSend-vst3-windows.zip (contains the RackBridgeSend.vst3 folder)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORK="${WORK:-$ROOT/work}"
OUT="$ROOT/out"
# DPF (DISTRHO Plugin Framework, ISC license) at a fixed commit, so builds are repeatable
DPF_REPO=https://github.com/DISTRHO/DPF
DPF_COMMIT=4238e1c7f0351bbe488d79f0899c540543ac7583

if [ "${1:-}" = --deps ]; then
	sudo apt-get update -q
	sudo apt-get install -y -q --no-install-recommends \
		g++-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix make git pkg-config zip ca-certificates
fi

DPF="$WORK/dpf"
if [ ! -d "$DPF/.git" ]; then
	git clone -q "$DPF_REPO" "$DPF"
fi
git -C "$DPF" fetch -q origin "$DPF_COMMIT" 2>/dev/null || git -C "$DPF" fetch -q origin
git -C "$DPF" checkout -q --force "$DPF_COMMIT"
git -C "$DPF" submodule update -q --init --recursive

B="$WORK/vst"
rm -rf "$B"
mkdir -p "$B" "$OUT"
cp -a "$ROOT/rackbridge/common" "$ROOT/rackbridge/vst-sender" "$B/"
make -C "$B/vst-sender" DPF_PATH="$DPF" WINDOWS=true \
	CC=x86_64-w64-mingw32-gcc-posix CXX=x86_64-w64-mingw32-g++-posix -j"$(nproc)"

cd "$B/vst-sender/bin"
cp "$ROOT/rackbridge/LICENSE" RackBridgeSend.vst3/LICENSE.txt
rm -f "$OUT/RackBridgeSend-vst3-windows.zip"
zip -q -r "$OUT/RackBridgeSend-vst3-windows.zip" RackBridgeSend.vst3
unzip -l "$OUT/RackBridgeSend-vst3-windows.zip"
