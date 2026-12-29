#!/usr/bin/env bash
# The libadwaita sheet rendered (owner decision Q-26, ui/tools/gen-gtk-themes.py libadwaita_css): tests/fixtures/adw-specimen.py on a
# scratch Xvfb display with the sheet as the user's gtk-4.0/gtk.css, as the session links it. libadwaita is the judge: it says the
# colour it gives a text in the accent, and the screenshot's histogram says the colour of the marks.
#  * a text in the accent takes the palette's accentInk (GF-RQ-107: libadwaita 1.6 and later read no accent_color);
#  * the progress bar, slider, level bar and selected tab take accentLine (GF-RQ-103), the default button keeps the accent;
#  * the focus of a field in a list, which libadwaita draws on the row, holds 3:1 on its ground (R-8.3);
#  * where libadwaita has a colour of its own (over a picture, for an error, a warning, a success), the marks do not change by one pixel;
#  * GTK reports no error in the sheet.
# The control: the same sheet without the two rules shows neither colour.
# Needs Xvfb, ImageMagick and python3 with PyGObject and libadwaita's introspection data; each missing piece is a SKIP.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
for tool in Xvfb magick python3; do
  command -v "$tool" >/dev/null || { echo "SKIP: libadwaita_sheet needs $tool"; exit 0; }
done
python3 -I -c "import gi; gi.require_version('Adw', '1'); from gi.repository import Adw" 2>/dev/null \
  || { echo "SKIP: libadwaita_sheet: no libadwaita introspection data"; exit 0; }
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/adw-sheet.XXXXXX")
xvfb_pid=""
stop_all() { [[ -n $xvfb_pid ]] && kill "$xvfb_pid" 2>/dev/null; wait 2>/dev/null; rm -rf "$tmp"; }
trap stop_all EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
fail=0
check() { if "$@"; then echo "PASS: $desc"; else echo "FAIL: $desc"; fail=1; fi; }
wait_until() { local n=$(($1 * 10)); shift; while ((n-- > 0)); do "$@" && return 0; sleep 0.1; done; return 1; }

mkdir -p "$tmp/themes" "$tmp/run"
chmod 700 "$tmp/run"
python3 -I "$root/ui/tools/gen-gtk-themes.py" "$tmp/themes" >/dev/null || { echo "FAIL: the themes are generated"; exit 1; }
exec 5>"$tmp/display"
Xvfb -displayfd 5 -screen 0 640x760x24 -nolisten tcp >"$tmp/xvfb.log" 2>&1 &
xvfb_pid=$!
wait_until 20 test -s "$tmp/display" || { echo "FAIL: Xvfb starts [$(head -n 1 "$tmp/xvfb.log")]"; exit 1; }
display=:$(head -n 1 "$tmp/display")

render() { # render <case> <sheet> <light|dark> [own]: $tmp/<case>.png and $tmp/<case>.log
  local home=$tmp/home-$1 app
  mkdir -p "$home/gtk-4.0"
  cp "$2" "$home/gtk-4.0/gtk.css"
  env -i PATH="$PATH" HOME="$home" XDG_CONFIG_HOME="$home" DISPLAY="$display" GDK_BACKEND=x11 GSK_RENDERER=cairo GTK_A11Y=none \
    GSETTINGS_BACKEND=memory DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent XDG_DATA_DIRS=/usr/share XDG_RUNTIME_DIR="$tmp/run" \
    GF_SPECIMEN_SCHEME="$3" ${4:+GF_SPECIMEN_OWN=1} python3 -I "$root/tests/fixtures/adw-specimen.py" 20 >"$tmp/$1.log" 2>&1 &
  app=$!
  wait_until 15 grep -q READY "$tmp/$1.log" || echo "  ($1 never drew its window)"
  sleep 0.8
  DISPLAY=$display magick import -window root "$tmp/$1.png"
  kill "$app" 2>/dev/null; wait "$app" 2>/dev/null
}
count() { # count <png> <#rrggbb>: the pixels of that colour
  magick "$1" -format %c histogram:info:- | python3 -I -c '
import re, sys
want = tuple(int(sys.argv[1][i:i + 2], 16) for i in (1, 3, 5))
total = 0
for line in sys.stdin:
    m = re.match(r"\s*(\d+):\s*\(\s*([\d.]+)\s*,\s*([\d.]+)\s*,\s*([\d.]+)", line)
    if m and all(abs(float(m.group(i + 2)) - want[i]) <= 1.5 for i in range(3)):
        total += int(m.group(1))
print(total)' "$2"
}
palette() { # palette <accent> <light|dark>: "accentInk accentLine accent" of the generator
  python3 -I -c '
import importlib.util, sys
spec = importlib.util.spec_from_file_location("g", sys.argv[1]); g = importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
p = g.palette(g.load(), sys.argv[2], sys.argv[3] == "dark")
print(p["accentInk"], p["accentLine"], p["accent"])' "$root/ui/tools/gen-gtk-themes.py" "$1" "$2"
}
# ring_of <case>: the contrast of the focused field's ring with the ground inside it, at the middle of its left edge
ring_of() {
  local x y w h
  read -r x y w h < <(sed -n 's/^FIELD //p' "$tmp/$1.log")
  [[ -n ${h:-} && $w -gt 0 ]] || { echo 0; return; }
  magick "$tmp/$1.png" -crop "16x1+$((x - 6))+$((y + h / 2))" +repage txt:- | python3 -I -c '
import re, sys
def lum(rgb):
    c = [v / 255 for v in rgb]
    c = [v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c]
    return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]
row = [tuple(int(h[i:i + 2], 16) for i in (0, 2, 4)) for h in re.findall(r"#([0-9A-F]{6})", sys.stdin.read())]
ground = lum(row[-1])
print("%.2f" % max((max(lum(p), ground) + 0.05) / (min(lum(p), ground) + 0.05) for p in row))'
}
ink_of() { sed -n 's/^ACCENT-TEXT //p' "$tmp/$1.log"; }

# Yellow and green: a light accent, whose marks have a shade of their own. The default accent in the dark appearance: a line of its own.
for c in "yellow light" "green light" "multicolor dark" "multicolor light" "blue dark"; do
  read -r accent scheme <<<"$c"
  name=$accent-$scheme
  sheet=$tmp/themes/Grassfield-$accent/gtk-4.0/libadwaita.css
  read -r ink line fill < <(palette "$accent" "$scheme")
  render "$name" "$sheet" "$scheme"
  desc="$accent, $scheme: a text in the accent is $ink [$(ink_of "$name")]"
  check test "$(ink_of "$name")" = "$ink"
  marks=$(count "$tmp/$name.png" "$line")
  desc="$accent, $scheme: the progress bar, slider, level bar and tab are in the horizon line's $line [$marks px]"
  check test "$marks" -gt 2000
  if [[ $line != "$fill" ]]; then
    fills=$(count "$tmp/$name.png" "$fill")
    desc="$accent, $scheme: the default button and the switch keep the accent $fill [$fills px]"
    check test "$fills" -gt 2000
  fi
  ring=$(ring_of "$name")
  desc="$accent, $scheme: the ring of the focused field holds 3:1 on its ground [$ring]"
  check awk -v r="$ring" 'BEGIN { exit !(r >= 3) }'
  desc="$accent, $scheme: GTK reports no error in the sheet"
  check test "$(grep -ciE "parsing error|parser error|parser warning" "$tmp/$name.log")" -eq 0
done

# The control: the sheet as it was, accent_color alone.
read -r ink line fill < <(palette yellow light)
grep -v -- "--accent-color:\|--grassfield-line" "$tmp/themes/Grassfield-yellow/gtk-4.0/libadwaita.css" >"$tmp/control.css"
render own "$tmp/themes/Grassfield-yellow/gtk-4.0/libadwaita.css" light own
render own-control "$tmp/control.css" light own
colours=$(magick "$tmp/own.png" -format %k info:)
differ=$(magick compare -metric AE "$tmp/own-control.png" "$tmp/own.png" null: 2>&1 | grep -oE '^[0-9.e+]+')
desc="over a picture and for an error, a warning or a success, libadwaita's own colours stay [$differ px differ, $colours colours drawn]"
check test "$differ" = 0 -a "$colours" -gt 10
render control "$tmp/control.css" light
desc="control: without the two rules libadwaita makes its own colour of the accent's text [$(ink_of control)] and draws the marks in the accent"
check test "$(ink_of control)" != "$ink" -a -n "$(ink_of control)" -a "$(count "$tmp/control.png" "$line")" -lt 200
sed 's/row\.entry\.focused/row.none.focused/g' "$tmp/themes/Grassfield-multicolor/gtk-4.0/libadwaita.css" >"$tmp/control-ring.css"
render control-ring "$tmp/control-ring.css" dark
desc="control: without its rule the ring of the focused field is under 3:1 in the dark appearance [$(ring_of control-ring)]"
check awk -v r="$(ring_of control-ring)" 'BEGIN { exit !(r > 1 && r < 3) }'
[[ -n ${LIBADWAITA_SHEET_KEEP:-} ]] && cp "$tmp"/*.png "$LIBADWAITA_SHEET_KEEP"
exit "$fail"
