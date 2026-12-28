#!/usr/bin/env bash
# The packaged QML is compiled beside its sources (packaging/arch/compile-qml.sh, ADR-0056 amendment 3): every .qml and .js of the
# migrated shell and of Grassfield.Ui gets its .qmlc or .jsc, a file that does not compile fails the package, and Qt loads the compiled
# files, not the sources, with an empty cache of the person's (its own log says so), whatever the sources' dates. Offscreen.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
[[ -x /usr/lib/qt6/qmlcachegen ]] || { echo "SKIP: qml_precompiled: qmlcachegen (qt6-declarative) is not installed"; exit 0; }
command -v qs >/dev/null || { echo "SKIP: qml_precompiled: Quickshell (qs) is not installed"; exit 0; }
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/qmlc.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fails=0
check() { if [[ $2 == "$3" ]]; then echo "PASS: qml_precompiled: $1"; else echo "FAIL: qml_precompiled: $1: got '$2', want '$3'"; fails=1; fi; }
compile=$root/packaging/arch/compile-qml.sh
cp -a "$root/shell" "$tmp/shell"
mkdir "$tmp/Grassfield"
cp -a "$root/ui/Grassfield/Ui" "$tmp/Grassfield/Ui"
python3 -I "$root/scripts/dev/migrate-qs-imports.py" --in-place "$tmp/shell" >/dev/null || { echo "FAIL: qml_precompiled: the tree migrates"; exit 1; }
sources=$(find "$tmp/shell" "$tmp/Grassfield" -type f \( -name '*.qml' -o -name '*.js' \) | wc -l)
out=$("$compile" "$tmp/shell" "$tmp/Grassfield" 2>&1)
check "the whole tree compiles ($sources files)" "$?:$(tail -n 1 <<<"$out")" "0:compile-qml: $sources files compiled"
[[ $out == compile-qml:* ]] || head -5 <<<"$out"
check "nothing else is left beside the sources" "$(find "$tmp/shell" "$tmp/Grassfield" -name '*.aotstats' | wc -l)" 0
# The apps' trees too (ADR-0056 amendment 4), each one the package installs as <app>/qml.
mkdir "$tmp/apps"
for q in "$root"/apps/*/qml; do cp -a "$q" "$tmp/apps/$(basename "$(dirname "$q")")"; done
apps=$(find "$tmp/apps" -type f \( -name '*.qml' -o -name '*.js' \) | wc -l)
out=$("$compile" "$tmp"/apps/* 2>&1)
check "the apps' files compile ($apps files)" "$?:$(tail -n 1 <<<"$out")" "0:compile-qml: $apps files compiled"
[[ $out == compile-qml:* ]] || head -5 <<<"$out"
pkgbuild=$root/packaging/arch/PKGBUILD
last=$(grep -nE 'cmake --install "\$srcdir/(settings|files|preview|screenshot|activity|memos|terminal|messages)-build"' "$pkgbuild" | tail -n 1 | cut -d: -f1)
at=$(grep -n 'compile-qml.sh" "$pkgdir"/usr/share/grassfield/\*/qml' "$pkgbuild" | cut -d: -f1)
check "the package compiles them once they are all installed" "$((${at:-0} > ${last:-0}))" 1
check "and the Store's, in its own package" "$(grep -c 'compile-qml.sh" "$pkgdir/usr/share/grassfield/store/qml"' "$pkgbuild")" 1
mkdir "$tmp/bad"; echo 'import QtQuick; Item { property int x: }' >"$tmp/bad/Bad.qml"
"$compile" "$tmp/bad" >/dev/null 2>&1; check "a file that does not compile stops the package" "$((($? != 0)))" 1
# A small configuration that loads two files by file: URL, as the packaged shell.qml does.
mkdir "$tmp/c"
printf 'import QtQuick\nimport Quickshell\nShellRoot { Loader { source: "file://%s/c/Core.qml" } }\n' "$tmp" >"$tmp/shell.qml"
printf 'import QtQuick\nimport "Logic.js" as Logic\nItem { Component.onCompleted: { console.log("core says", Logic.f(2)); Qt.callLater(Qt.quit); } }\n' >"$tmp/c/Core.qml"
printf 'function f(x) { return x * 21; }\n' >"$tmp/c/Logic.js"
"$compile" "$tmp/c" >/dev/null
touch -d '2001-01-01' "$tmp/c/Core.qml"
mkdir -m 700 "$tmp/rt" "$tmp/home"
log=$(env -u WAYLAND_DISPLAY HOME="$tmp/home" XDG_CACHE_HOME="$tmp/cache" XDG_RUNTIME_DIR="$tmp/rt" QT_QPA_PLATFORM=offscreen QT_FORCE_STDERR_LOGGING=1 \
  QT_LOGGING_RULES='qt.qml.diskcache.debug=true' timeout 30 qs -p "$tmp/shell.qml" --no-color 2>&1)
check "the shell runs from the compiled files" "$(grep -c 'core says 42' <<<"$log")" 1
check "Qt compiles neither source" "$(grep -cE 'Error (loading|saving).*(Core\.qml|Logic\.js)' <<<"$log")" 0
check "and has nothing to put in the person's cache" "$(find "$tmp/cache" -name '*.qmlc' -o -name '*.jsc' 2>/dev/null | wc -l)" 0
exit "$fails"
