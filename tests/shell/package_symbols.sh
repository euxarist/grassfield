#!/usr/bin/env bash
# The desktop package's step that makes the module Grassfield.Ui (packaging/arch/PKGBUILD): the interface's symbols go into a QML root
# that the lock and the login screen import, so nothing but plain .svg files comes with them. The lines are the PKGBUILD's own, run on a
# copy of the module and of the symbols (no makepkg, no package installed). Security review (R12) of 2026-12-31.
set -euo pipefail
export LC_ALL=C
umask 022
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/package-symbols.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fail=0
pass() { echo "PASS: package symbols: $*"; }
bad() { echo "FAIL: package symbols: $*"; fail=1; }

# The two guards and the step, between lines that the PKGBUILD must keep.
{
  sed -n '/^_no_hidden() {$/,/^}$/p; /^_only_symbols() {$/,/^}$/p' "$root/packaging/arch/PKGBUILD"
  echo 'step() {'
  sed -n '/^  # Design system as a regular QML module/,/^  install -Dm644 -t "\$pkgdir\/usr\/share\/fonts\/grassfield"/p' "$root/packaging/arch/PKGBUILD"
  echo '}'
} >"$tmp/step.sh"
if [[ $(grep -c '^_no_hidden() {$\|^_only_symbols() {$\|/usr/share/fonts/grassfield"' "$tmp/step.sh") == 3 ]]; then pass "the step is read from the PKGBUILD"
else bad "the step was not found in the PKGBUILD"; exit 1; fi

mkdir -p "$tmp/clean/ui/Grassfield" "$tmp/clean/branding/icons"
cp -a "$root/ui/Grassfield/Ui" "$tmp/clean/ui/Grassfield/"
cp -a "$root/branding/icons/symbolic" "$tmp/clean/branding/icons/"
chmod -R u=rwX,go=rX "$tmp/clean"

# run <tree> [step file]: the step on that tree, into $tmp/pkg
run() {
  rm -rf "$tmp/pkg"
  (root=$1 pkgdir=$tmp/pkg; set +e; . "${2:-$tmp/step.sh}"; step) >"$tmp/out" 2>&1
}
symbols=$tmp/pkg/usr/lib/qt6/qml/Grassfield/Ui/icons

if run "$tmp/clean" && diff -r "$root/branding/icons/symbolic" "$symbols" >/dev/null && [[ ! -L $symbols && -f $symbols/16/lock.svg && -f $symbols/20/lock.svg ]]
then pass "every symbol is in the module, with the drawings for 16 and 20 px"
else bad "the symbols of the package are not the tree's: $(tail -n 3 "$tmp/out")"; fi
odd=$(find "$tmp/pkg" \( -type l -o -type f ! -perm 644 -o -type d ! -perm 755 \) -print | head -n 3)
if [[ -z $odd ]]; then pass "no link, files 644 and folders 755"; else bad "a link or another mode: $odd"; fi
if [[ ! -e $tmp/pkg/usr/lib/qt6/qml/Grassfield/Ui/fonts ]] && diff <(cd "$root/ui/Grassfield/Ui/fonts" && sha256sum ./*.ttf) <(cd "$tmp/pkg/usr/share/fonts/grassfield" && sha256sum ./*) >/dev/null
then pass "the typefaces are installed once, for every program"; else bad "the typefaces are not the tree's, or are there twice"; fi

# plant <label> <command in the tree>: the step refuses that tree
plant() {
  rm -rf "$tmp/planted"; cp -a "$tmp/clean" "$tmp/planted"
  (cd "$tmp/planted" && eval "$2")
  if run "$tmp/planted"; then bad "$1 goes into the package"; elif grep -q '^PKGBUILD: .* refused in ' "$tmp/out"; then pass "$1 is refused"; else bad "$1: the step failed for another reason: $(tail -n 2 "$tmp/out")"; fi
}
plant "a hidden QML file among the symbols" 'echo "import QtQuick" >branding/icons/symbolic/.x.qml'
plant "a QML file among the symbols" 'echo "import QtQuick" >branding/icons/symbolic/Evil.qml'
plant "a hidden script beside the small drawings" 'echo "x" >branding/icons/symbolic/16/.h.js'
plant "a hidden symbol" 'cp branding/icons/symbolic/lock.svg branding/icons/symbolic/.lock.svg'
plant "a symbol that is a link" 'ln -s /etc/passwd branding/icons/symbolic/20/zz.svg'
plant "a link to a folder" 'ln -s /etc branding/icons/symbolic/32'
plant "a symbols folder that is itself a link" 'mv branding/icons/symbolic branding/icons/elsewhere && ln -s "$PWD/branding/icons/elsewhere" branding/icons/symbolic'
plant "a hidden QML file of the module" 'echo "import QtQuick" >ui/Grassfield/Ui/.x.qml'

# Control: with the guard before the copy, as it was, the hidden file goes in.
awk '/_only_symbols "\$pkgdir/ { next } /^  _no_hidden "\$pkgdir/ { next } { print } /^  cp -a .*\/ui\/Grassfield\/Ui\/\."/ { print "  _no_hidden \"$pkgdir/usr/lib/qt6/qml/Grassfield/Ui\" || return 1" }' "$tmp/step.sh" >"$tmp/former.sh"
rm -rf "$tmp/planted"; cp -a "$tmp/clean" "$tmp/planted"; echo "import QtQuick" >"$tmp/planted/branding/icons/symbolic/.x.qml"
if run "$tmp/planted" "$tmp/former.sh" && [[ -f $symbols/.x.qml ]]; then pass "control: with the guard before the copy, a hidden file goes in"
else bad "control: the former order was not reproduced: $(tail -n 2 "$tmp/out")"; fi
exit "$fail"
