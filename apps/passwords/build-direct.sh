#!/usr/bin/env bash
# Direct build of Grassfield Passwords with g++ (see CMakeLists.txt; ADR-0114).
# Usage: apps/passwords/build-direct.sh [--install-paths]   (.dev/build/grassfield-passwords; --install-paths bakes /usr/share)
#        apps/passwords/build-direct.sh --tests [--asan]     (.dev/build/passwords-unit-tests, or -asan with
#                                                         -fsanitize=address,undefined)
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(git -C "$here" rev-parse --show-toplevel)
out=$root/.dev/build
mkdir -p "$out"

# GCC 16 warns inside Qt headers (-Wsfinae-incomplete); keep our own warnings visible.
cxxflags=(-std=c++17 -O2 -Wall -Wextra -Wno-sfinae-incomplete -fPIC "-DGRASSFIELD_VERSION=\"$(tr -d "[:space:]" <"$root/VERSION")\"")
suffix=""
if [[ " $* " == *" --asan "* ]]; then
  cxxflags+=(-g -fsanitize=address,undefined -fno-omit-frame-pointer)
  suffix="-asan"
fi
core=("$here"/src/{passwordlogic,otp,otpmigration,otppicture,csv,secretvault,confirmation,tool,passkeys,kdbx,kdbxentries,syncplan,sync,synconce,devices,codes,passwordsapp}.cpp
  "$root"/apps/messages/src/rowmodel.cpp "$root"/apps/phone-camera/src/code.cpp
  "$root"/apps/screenshot/src/appearance.cpp)
includes=(-I"$here/src" -I"$here/.." -I"$root/apps/messages/src" -I"$root/apps/screenshot/src" -I"$root/ui/i18n")
moc=/usr/lib/qt6/moc
[[ -x $moc ]] || moc=$(command -v moc-qt6 || command -v moc)
generated=()
for m in "$here"/src/{passwordsapp,confirmation,passkeys,sync,devices,codes} "$root/apps/messages/src/rowmodel" "$root/apps/screenshot/src/appearance"; do
  "$moc" "$m.h" -o "$out/moc_passwords_${m##*/}$suffix.cpp"
  generated+=("$out/moc_passwords_${m##*/}$suffix.cpp")
done

case ${1:-} in
  --tests)
    "$moc" "$root/tests/unit/passwords/tst_confirmation.cpp" -o "$out/tst_confirmation.moc"
    # shellcheck disable=SC2046
    g++ "${cxxflags[@]}" "${includes[@]}" -I"$out" $(pkg-config --cflags Qt6Core Qt6Gui Qt6DBus libsecret-1 libcrypto zlib) \
      "${core[@]}" "${generated[@]}" "$root"/tests/unit/passwords/tst_*.cpp \
      $(pkg-config --libs Qt6Core Qt6Gui Qt6DBus libsecret-1 libcrypto zlib) -lgtest -pthread -o "$out/passwords-unit-tests$suffix"
    echo "built $out/passwords-unit-tests$suffix"
    ;;
  "" | --install-paths)
    defs=()
    if [[ ${1:-} != "--install-paths" ]]; then
      defs+=("-DGRASSFIELD_PASSWORDS_QML_DIR=\"$here/qml\"")
    fi
    "$moc" "$here/src/passwordsinstance.h" -o "$out/moc_passwords_passwordsinstance.cpp"
    generated+=("$out/moc_passwords_passwordsinstance.cpp")
    qtver=$(pkg-config --modversion Qt6Gui)
    # windowchrome.h (ADR-0015) needs one Qt private header and libwayland-client.
    # shellcheck disable=SC2046
    g++ "${cxxflags[@]}" "${defs[@]}" "${includes[@]}" \
      $(pkg-config --cflags Qt6Gui Qt6Qml Qt6Quick Qt6DBus libsecret-1 libcrypto zlib wayland-client) \
      -I"/usr/include/qt6/QtGui/$qtver" -I"/usr/include/qt6/QtGui/$qtver/QtGui" -I"/usr/include/qt6/QtCore/$qtver" \
      "${core[@]}" "${generated[@]}" "$here/src/main.cpp" \
      $(pkg-config --libs Qt6Gui Qt6Qml Qt6Quick Qt6DBus libsecret-1 libcrypto zlib) -lwayland-client -pthread -o "$out/grassfield-passwords"
    echo "built $out/grassfield-passwords"
    # A dev session (scripts/dev/devenv.sh puts .dev/share first in XDG_DATA_DIRS) finds the entry and the icon here, so the
    # menu bar and Apps name it and Apps starts this build. Only under .dev/share, never in the owner's data directories.
    if [[ ${1:-} != "--install-paths" ]]; then
      share=$root/.dev/share
      mkdir -p "$share/applications" "$share/icons/hicolor/scalable/apps"
      sed "s|^Exec=grassfield-passwords$|Exec=$out/grassfield-passwords|" "$here/org.grassfield.Passwords.desktop" \
        >"$share/applications/org.grassfield.Passwords.desktop"
      cp "$root/branding/icons/apps/org.grassfield.Passwords.svg" "$share/icons/hicolor/scalable/apps/"
    fi
    ;;
  *)
    echo "usage: apps/passwords/build-direct.sh [--install-paths] | --tests [--asan]" >&2
    exit 2
    ;;
esac
