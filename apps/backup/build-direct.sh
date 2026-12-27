#!/usr/bin/env bash
# Direct build of grassfield-backup with g++ (see CMakeLists.txt). Output: .dev/build/grassfield-backup.
# Usage: apps/backup/build-direct.sh
#        apps/backup/build-direct.sh --tests            (the unit tests: .dev/build/backup-unit-tests)
#        apps/backup/build-direct.sh --tests --asan     (the same with -fsanitize=address,undefined)
#        apps/backup/build-direct.sh --out DIR          (the program into DIR instead of .dev/build)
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

if ((tests)); then
  # shellcheck disable=SC2046
  g++ "${cxxflags[@]}" -I"$here/src" $(pkg-config --cflags Qt6Core) \
    "$root/tests/unit/backup/tst_logic.cpp" "$root/tests/unit/backup/tst_placing.cpp" "$here/src/logic.cpp" "$here/src/placing.cpp" \
    $(pkg-config --libs Qt6Core) -lgtest -lgtest_main -pthread -o "$out/backup-unit-tests$suffix"
  echo "built $out/backup-unit-tests$suffix"
  exit 0
fi

moc=$(pkg-config --variable=libexecdir Qt6Core)/moc
[[ -x $moc ]] || moc=/usr/lib/qt6/moc
gen=$(mktemp -d)
trap 'rm -rf "$gen"' EXIT
for header in "$here/src/engine.h" "$here/src/restic.h" "$here/../ongoing.h"; do
  "$moc" "$header" -o "$gen/moc_$(basename "$header" .h).cpp"
done
# One g++ per source, side by side: Qt's D-Bus and JSON headers make each of them slow.
# shellcheck disable=SC2207
flags=("${cxxflags[@]}" -I"$here/src" -I"$here/.." -I"$root/ui/i18n" $(pkg-config --cflags Qt6Core Qt6DBus libsecret-1))
jobs=()
for source in "$here"/src/*.cpp "$gen"/moc_*.cpp; do
  g++ "${flags[@]}" -c "$source" -o "$gen/$(basename "$source" .cpp).o" &
  jobs+=($!)
done
for job in "${jobs[@]}"; do wait "$job"; done
# shellcheck disable=SC2046
g++ "${cxxflags[@]}" "$gen"/*.o $(pkg-config --libs Qt6Core Qt6DBus libsecret-1) -o "$out/grassfield-backup$suffix"
echo "built $out/grassfield-backup$suffix"
