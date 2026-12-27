#!/bin/sh
# Makes a fixture folder of the Store's kind (GRASSFIELD_STORE_FIXTURE, apps/store/src/storeenv.h) at $1 for the tests of `grassland`: fake
# pacman, pacman-conf and flatpak that answer from the texts beside this script, and small app data. Nothing of the system is read.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
to=$1
mkdir -p "$to/bin" "$to/swcatalog/xml" "$to/flatpak/appstream/flathub/$(uname -m)/active" "$to/sync" "$to/omarchy/install" "$to/applications" \
  "$to/run/grassfield-store" "$to/run/store"
cp "$here"/bin/* "$to/bin/"
chmod 755 "$to"/bin/*
cp "$here/sync.txt" "$here/local.txt" "$to/"
gzip -c "$here/arch.xml" >"$to/swcatalog/xml/extra.xml.gz"
sed "s/@ARCH@/$(uname -m)/g" "$here/flathub.xml" | gzip -c >"$to/flatpak/appstream/flathub/$(uname -m)/active/appstream.xml.gz"
printf 'chromium\nmpv\n' >"$to/omarchy/install/omarchy-base.packages"
: >"$to/omarchy/install/omarchy-other.packages"
: >"$to/pacman.log"
