#!/usr/bin/env bash
# Builds the Wayland clients of gate P3 into OUTDIR (default: this tree's .dev/tools): presentprobe, the presentation-time probe, or
# gesturewindow, the window its signature gestures open and resize.
#   tests/tools/presentprobe/build.sh [OUTDIR] [presentprobe|gesturewindow]    prints the binary's path; rebuilds only when a source is newer
# Needs wayland-scanner, wayland-protocols (presentation-time, xdg-shell, xdg-decoration), libwayland-client and a C compiler (cc). The
# wlr-layer-shell protocol file is in this directory (wlroots, Drew DeVault's notice in the file). Test tooling, not packaged.
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
out=${1:-$(git -C "$src" rev-parse --show-toplevel)/.dev/tools}
name=${2:-presentprobe}
bin=$out/$name
gen=$out/$name-gen
protocols=$(pkg-config --variable=pkgdatadir wayland-protocols) || { echo "$name: wayland-protocols not found (pkg-config)" >&2; exit 2; }
command -v wayland-scanner >/dev/null || { echo "$name: wayland-scanner not found" >&2; exit 2; }
case $name in
  presentprobe) xmls=("$protocols/stable/presentation-time/presentation-time.xml" "$protocols/stable/xdg-shell/xdg-shell.xml" "$src/wlr-layer-shell-unstable-v1.xml") ;;
  gesturewindow) xmls=("$protocols/stable/xdg-shell/xdg-shell.xml" "$protocols/unstable/xdg-decoration/xdg-decoration-unstable-v1.xml") ;;
  *) echo "usage: build.sh [OUTDIR] [presentprobe|gesturewindow]" >&2; exit 2 ;;
esac
if [[ -x $bin && $bin -nt $src/$name.c && $bin -nt $src/wlr-layer-shell-unstable-v1.xml && $bin -nt $src/build.sh ]]; then
  echo "$bin"
  exit 0
fi
mkdir -p "$gen"
code=()
for xml in "${xmls[@]}"; do
  protocol=$(basename "$xml" .xml)
  wayland-scanner client-header "$xml" "$gen/$protocol-client-protocol.h"
  wayland-scanner private-code "$xml" "$gen/$protocol-protocol.c"
  code+=("$gen/$protocol-protocol.c")
done
# shellcheck disable=SC2046
${CC:-cc} -std=gnu11 -O2 -Wall -Wextra -Werror -I"$gen" "$src/$name.c" "${code[@]}" $(pkg-config --cflags --libs wayland-client) -o "$bin.tmp"
mv "$bin.tmp" "$bin"
echo "$bin"
