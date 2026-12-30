#!/usr/bin/env bash
# Direct build of grassfield-phone-camera with g++ (see CMakeLists.txt). Output: .dev/build/grassfield-phone-camera.
# Usage: apps/phone-camera/build-direct.sh
#        apps/phone-camera/build-direct.sh --tests            (the unit tests: .dev/build/phone-camera-unit-tests)
#        apps/phone-camera/build-direct.sh --asan             (either with -fsanitize=address,undefined, named -asan)
#        apps/phone-camera/build-direct.sh --out DIR          (into DIR instead of .dev/build)
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(git -C "$here" rev-parse --show-toplevel)
out=$root/.dev/build
tests=0
cxxflags=(-std=c++17 -O2 -Wall -Wextra -Wno-sfinae-incomplete -fPIC)
suffix=""
while (($#)); do
  case $1 in
    --tests) tests=1 ;;
    --asan) cxxflags+=(-g -fsanitize=address,undefined -fno-omit-frame-pointer); suffix="-asan" ;;
    --out) out=$2; shift ;;
    *) echo "usage: $0 [--tests] [--asan] [--out DIR]" >&2; exit 2 ;;
  esac
  shift
done
mkdir -p "$out"

name=grassfield-phone-camera
packages=(Qt6Core Qt6Gui Qt6Network libcrypto libpipewire-0.3)
libs=()
sources=("$here"/src/*.cpp)
if ((tests)); then
  name=phone-camera-unit-tests
  packages=(Qt6Core Qt6Gui Qt6Network libcrypto)
  libs=(-lgtest -lgtest_main -pthread)
  sources=("$root"/tests/unit/phone-camera/*.cpp "$here"/src/{certificate,code,desk,documents,gate,loopback,network,picture,request,sandbox,server,show}.cpp)
fi
objects=$(mktemp -d)
trap 'rm -rf "$objects"' EXIT
# One g++ per source, two at a time.
# shellcheck disable=SC2207
flags=("${cxxflags[@]}" -I"$here/src" -I"$here/.." $(pkg-config --cflags "${packages[@]}"))
export objects
printf '%s\0' "${sources[@]}" | xargs -0 -P 2 -I{} sh -c 'source=$1; shift; g++ "$@" -c "$source" -o "$objects/$(basename "$source" .cpp).o"' _ {} "${flags[@]}"
# shellcheck disable=SC2046
g++ "${cxxflags[@]}" "$objects"/*.o $(pkg-config --libs "${packages[@]}") "${libs[@]}" -o "$out/$name$suffix"
echo "built $out/$name$suffix"
