#!/usr/bin/env bash
# Direct build of `grassland` with g++, as apps/store/build-direct.sh builds the Store (CMakeLists.txt there is the packaged build).
# Usage: apps/store/cli/build-direct.sh                   .dev/build/grassland
#        apps/store/cli/build-direct.sh --tests [--asan]  .dev/build/grassland-unit-tests, or -asan with -fsanitize=address,undefined
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(git -C "$here" rev-parse --show-toplevel)
src=$root/apps/store/src
out=$root/.dev/build
suffix=""
extra=()
[[ ${1:-} != "--tests" ]] || suffix=-tests
if [[ ${2:-} == "--asan" ]]; then
  suffix+=-asan
  extra=(-g -fsanitize=address,undefined -fno-omit-frame-pointer)
fi
obj=$out/grassland$suffix.d
mkdir -p "$obj"
moc=/usr/lib/qt6/moc
[[ -x $moc ]] || moc=$(command -v moc-qt6 || command -v moc)
# GCC 16 warns inside Qt headers (-Wsfinae-incomplete); keep our own warnings visible.
read -ra qt < <(pkg-config --cflags Qt6Core Qt6Gui Qt6Network Qt6DBus zlib)
cxxflags=(-std=c++17 -O2 -Wall -Wextra -Wno-sfinae-incomplete -fPIC "-DGRASSFIELD_VERSION=\"$(tr -d "[:space:]" <"$root/VERSION")\"" "${extra[@]}"
  -I"$here" -I"$src" -I"$root/apps" -I"$root/ui/i18n" "${qt[@]}"
  "-DGRASSFIELD_ROOT=\"$root\"" "-DGRASSLAND_FIXTURES=\"$root/tests/fixtures/grassland\"")
for h in "$src"/storebackend.h "$src"/operations.h "$src"/systemupdate.h "$root/apps/ongoing.h"; do
  "$moc" "$h" -o "$obj/moc_$(basename "$h" .h).cpp"
done
# The Store's backend (every source but the window's own), grassland's modules, and main.cpp or the tests.
sources=("$obj"/moc_*.cpp)
for f in "$src"/*.cpp "$here"/*.cpp; do
  case $f in "$src/main.cpp" | "$src/screenshotprovider.cpp" | "$here/main.cpp") ;; *) sources+=("$f") ;; esac
done
libs=()
target=$out/grassland
if [[ ${1:-} == "--tests" ]]; then
  sources+=("$root"/tests/unit/grassland/tst_*.cpp)
  libs=(-lgtest -lgtest_main -pthread)
  target=$out/grassland-unit$suffix
else
  sources+=("$here/main.cpp")
fi
printf '%s\0' "${sources[@]}" | xargs -0 -P "$(nproc)" -I{} sh -c 'f=$1; shift; o=$1/$(basename "$(dirname "$f")")-$(basename "$f" .cpp).o; shift; exec g++ "$@" -c "$f" -o "$o"' _ {} "$obj" "${cxxflags[@]}"
objects=()
for f in "${sources[@]}"; do
  objects+=("$obj/$(basename "$(dirname "$f")")-$(basename "$f" .cpp).o")
done
read -ra qtlibs < <(pkg-config --libs Qt6Core Qt6Gui Qt6Network Qt6DBus zlib)
g++ "${extra[@]}" "${objects[@]}" "${qtlibs[@]}" "${libs[@]}" -o "$target"
echo "built $target"
