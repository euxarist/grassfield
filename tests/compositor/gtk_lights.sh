#!/usr/bin/env bash
# L1 nested scenario (ADR-0015 amendment 2026-11-04; cahier des charges R-4.1): the generated GTK themes (ui/tools/gen-gtk-themes.py) draw
# the title buttons of a GTK 3 and a GTK 4 header bar as the capsule of the plugin and of the apps. tests/fixtures/gtk-headerbar.py
# (GTK 3, GTK 4 without libadwaita) takes the app id of a third-party-list entry (org.gnome.Evince: tagged client chrome, no plugin
# bar) and the theme through GTK_THEME; then Evince itself when it is installed. Measured on the captures (chrome_measure.py),
# expected as capsule_look.sh says, over the header bar's own colour (its height is GTK's, so the capsule's row is found in the picture):
#   active, the pointer away   one capsule of the tokens' size at window.capsuleInsetTitlebar from the side, its fill and outline the
#                              ink's, the three symbols in their buttons, no disc
#   pointer on close           Terre and its white symbol on that button only; in GTK 4 the capsule also takes the accent (GTK 3
#                              never sets :hover on the box that holds the buttons)
#   pointer on maximize        the accent with its text colour
#   not active                 the outline only and dimmed symbols
#
# Usage: tests/compositor/gtk_lights.sh [--light|--dark]   (the theme variant the GTK clients get; default light)
# NESTED only, bare: needs scripts/dev/nested-up.sh with the plugin and its private bus (.dev/bus.address), at scale 1. Clients start
# through scripts/dev/isolated.sh (isolated homes, the themes generated into the isolated XDG_DATA_HOME), on the nested socket and the
# private bus. Every look waits for its state (8 s at most). Captures: .dev/gtk-lights/*.png.
# Exit: 0 PASS (every measure), 1 FAIL, 2 usage or environment error.
set -uo pipefail

root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
dev=$root/.dev
out=${GTL_OUTPUT:-GF-REF}
# shellcheck source=../../scripts/dev/pidfile.sh
. "$root/scripts/dev/pidfile.sh"
# shellcheck source=capsule_look.sh
. "$root/tests/compositor/capsule_look.sh" || exit 2
dev_nested_target "$dev" || exit 2
sock=$DEV_NESTED_SOCK
bus=$(cat "$dev/bus.address" 2>/dev/null || true)
case $bus in
  unix:path=/tmp/dbus-*) ;;
  *) echo "gtk_lights: no private bus (.dev/bus.address; nested-up.sh starts it)" >&2; exit 2 ;;
esac
appearance=light
case ${1:-} in --dark) appearance=dark ;; --light | "") ;; *) echo "usage: gtk_lights.sh [--light|--dark]" >&2; exit 2 ;; esac

work=$dev/gtk-lights
rm -rf "$work" "$dev/isolated/gtl"
mkdir -p "$work" "$dev/isolated/gtl/data/themes"
python3 -I "$root/ui/tools/gen-gtk-themes.py" "$dev/isolated/gtl/data/themes" >/dev/null || { echo "gtk_lights: the themes did not generate" >&2; exit 2; }
log=$work/run.log
say() { printf '%s %s\n' "$(date '+%H:%M:%S')" "$*" | tee -a "$log"; }
fail=0
check() { # <label> <0 = ok> <details>
  if [[ $2 == 0 ]]; then say "  $1: OK   ($3)"; else say "  $1: FAIL ($3)"; fail=1; fi
}
ctl() { timeout 10 "$root/scripts/nestctl" "$@"; }
pointer() { timeout 30 "$root/scripts/dev/pointer.sh" output "$out" "$@" >>"$log" 2>&1; }
client_run() { # <name> <command...>: isolated, on the nested socket and the private bus
  local name=$1
  shift
  WAYLAND_DISPLAY=$sock DBUS_SESSION_BUS_ADDRESS=$bus GDK_BACKEND=wayland setsid "$root/scripts/dev/isolated.sh" --name gtl -- "$@" >>"$log" 2>&1 </dev/null &
  echo $!
}

read -r mon_x mon_y mon_w mon_h scale < <(ctl monitors -j | jq -r --arg o "$out" '.[] | select(.name == $o) | "\(.x) \(.y) \(.width) \(.height) \(.scale)"')
[[ -n ${mon_w:-} ]] || { echo "gtk_lights: output $out not found" >&2; exit 2; }
[[ $scale == 1 || $scale == 1.0 ]] || { echo "gtk_lights: measures at scale 1, $out is at $scale (nested-up.sh without --ref-scale)" >&2; exit 2; }
ctl -j plugin list | jq -e '[.[]? | select(.name == "grassfield-compositor")] | length > 0' >/dev/null \
  || { echo "gtk_lights: the plugin is not loaded" >&2; exit 2; }

pids=()
cleanup() {
  local p
  for p in "${pids[@]}"; do pkill -P "$p" 2>/dev/null; kill "$p" 2>/dev/null; done
}
trap cleanup EXIT

client() { ctl clients -j | jq -r --arg c "$1" ".[] | select(.class | test(\$c)) | $2" | head -1; }
settled() { # <class regex>: the window is there, at the same place and size twice in a row (40 s at most)
  local last="" now
  for _ in $(seq 1 160); do
    now=$(client "$1" '"\(.at) \(.size)"')
    [[ -n $now && $now == "$last" ]] && return 0
    last=$now
    sleep 0.25
  done
  return 1
}
wait_gone() { local i; for i in $(seq 1 40); do [[ -z $(client "$1" .address) ]] && return 0; sleep 0.25; done; return 1; }
place() { # <class regex> <x> <y>
  ctl dispatch "hl.dsp.window.move({ x = $((mon_x + $2)), y = $((mon_y + $3)), window = 'address:$(client "$1" .address)' })" >>"$log" 2>&1
  settled "$1"
}
away() { pointer abs $((mon_w * 4 / 5)) $((mon_h * 4 / 5)) sleep 200; } # the pointer rests away from every window
stop_app() { pkill -P "$1" 2>/dev/null; kill "$1" 2>/dev/null; wait_gone "$2" || say "  ($2 still mapped after the stop)"; }

inset=$(window_token capsuleInsetTitlebar)
first=$((inset + $(window_token capsulePadding) + $(window_token capsuleButtonSize) / 2)) pitch=$(($(window_token capsuleButtonSize) + $(window_token capsuleGap)))
X=160 Y=140
row="" # the capsule's middle, found once in the first picture of each window (a pointer's image lies across the next ones)
capture() { # <name>: the output, and the measure of the capsule in the header bar at X,Y -> m[...]
  local bg
  WAYLAND_DISPLAY=$sock timeout 10 grim -t ppm -o "$out" "$work/$1.ppm" 2>>"$log"
  magick "$work/$1.ppm" "$work/$1.png"
  bg=$(magick "$work/$1.ppm" -format "%[hex:p{$((X + inset + capsule_w + 2)),$((Y + 23))}]" info: | cut -c1-6)
  # GTK's ink is the text colour of the appearance, and its outline a shadow inside the capsule, over the fill.
  palette_for "$appearance" "$bg" "$(jq -r --arg a "$appearance" '.color[$a].text.value' "$root/ui/tokens/tokens.json" | tr -d '#')"
  rest_edge=$(over "$rest_fill" "$ink_hex" "$(window_token capsuleOutlineOpacity)")
  # The theme's accent is the default one of its own appearance, whatever the shell shows.
  accent_hex=$(jq -r --arg a "$appearance" '.color[$a].accent.value' "$root/ui/tokens/tokens.json" | tr -d '#')
  accent_text=$(jq -r --arg a "$appearance" '.color[$a].accentText.value' "$root/ui/tokens/tokens.json" | tr -d '#')
  hover_fill=$(over "$bg" "$accent_hex" "$(window_token capsuleHoverTintOpacity)")
  python3 -I "$root/tests/compositor/chrome_measure.py" "$work/$1.ppm" "$X" "$Y" 420 0 "$first" "$((first + pitch))" "$((first + 2 * pitch))" "$([[ -n ${row:-} ]] && echo $((Y - row)) || echo auto)" \
    "bar=$bg" "fill=$bg" >"$work/$1.txt" 2>>"$log"
  unset m
  declare -gA m=()
  local k v
  while IFS='=' read -r k v; do m[$k]=$v; done <"$work/$1.txt"
  [[ -z ${row:-} ]] || m[capsule_middle]=$row
}
# look <label> <name> <look and its argument...>: captures until the capsule has that look (8 s at most), then checks it.
look() {
  local label=$1 name=$2 n top=-99
  shift 2
  for n in $(seq 1 16); do
    capture "$name"
    top=$((${m[capsule_middle]:--99} - capsule_h / 2))
    "$@" && capsule_box_ok $((X + inset)) "$top" && symbols_ok $((X + inset)) "$top" && break
    sleep 0.5
  done
  "$@"
  check "$label: its tones" $? "$(seen); bar $bar_hex, at rest fill $rest_fill, edge $rest_edge, ink $ink_hex, dimmed $dim_ink; accent ${accent_hex:-none pushed}, hovered fill $hover_fill"
  capsule_box_ok $((X + inset)) "$top" && symbols_ok $((X + inset)) "$top"
  check "$label: one capsule of ${capsule_w}x$capsule_h, $inset px from the side, the symbols in their buttons" $? "looked $n time(s)"
}
gtk3_hover() { # GTK 3: the button's own disc over the capsule at rest
  near "${m[fill]:-}" "$rest_fill" || return 1
  case $1 in
    close) discs_ok close "$close_hex" && near "${m[close_ink]:-}" "$close_ink" 28 ;;
    *) discs_ok "$1" "$accent_hex" && near "${m[${1}_ink]:-}" "$accent_text" 28 ;;
  esac
}

theme=Grassfield-multicolor
[[ $appearance == dark ]] && theme=$theme-dark

# One window at X,Y in the states its capsule has. <label> <class regex> <hover look: look_hover (GTK 4) | gtk3_hover> <command...>
states() {
  local label=$1 cls=$2 hover=$3 p q
  row=""
  shift 3
  say "$label (theme $theme)"
  p=$(client_run "$label" env GTK_THEME="$theme" "$@")
  pids+=("$p")
  if ! settled "$cls"; then
    check "$label: mapped" 1 "no window of class $cls"
    stop_app "$p" "$cls"
    return
  fi
  place "$cls" "$X" "$Y"
  away
  look "$label, active" "$label-active" look_rest
  row=${m[capsule_middle]:--1}
  if ((row < 0)); then row=""; else
    # Low and right in the button: the pointer's picture, which GTK sets itself, lies across no symbol.
    pointer abs $((X + first + 7)) $((row + 8)) sleep 200
    look "$label, pointer on close" "$label-close" "$hover" close
    pointer abs $((X + first + 2 * pitch + 7)) $((row + 8)) sleep 200
    look "$label, pointer on maximize" "$label-zoom" "$hover" zoom
  fi
  # Another window takes the focus.
  q=$(client_run foot foot --window-size-pixels=400x240)
  pids+=("$q")
  settled '^foot$' && place '^foot$' 900 420
  away
  look "$label, not active" "$label-inactive" look_inactive
  stop_app "$q" '^foot$'
  stop_app "$p" "$cls"
}

say "gtk_lights: output $out ${mon_w}x${mon_h}, bus $bus, appearance $appearance"
fixture=$root/tests/fixtures/gtk-headerbar.py
states gtk3 '^org\.gnome\.Evince$' gtk3_hover python3 -I "$fixture" 3 0 org.gnome.Evince
states gtk4 '^org\.gnome\.Evince$' look_hover python3 -I "$fixture" 4 0 org.gnome.Evince
if command -v evince >/dev/null; then
  states evince '^org\.gnome\.Evince$' gtk3_hover evince
else
  say "evince: not checked (not installed)"
fi

say "captures: $work/*.png"
if ((fail)); then say "gtk_lights: FAIL"; exit 1; fi
say "gtk_lights: PASS"
exit 0
