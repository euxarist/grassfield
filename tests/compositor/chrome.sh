#!/usr/bin/env bash
# Window chrome scenario (spec FR2-FR4c): the plugin's titlebar, its capsule (cahier des charges R-4.1) and the window's corner
# radii, measured on GF-REF captures (tests/compositor/chrome_measure.py).
#
# Usage: tests/compositor/chrome.sh
# NESTED only: needs scripts/dev/nested-up.sh. Pointer input goes through scripts/dev/pointer.sh, clients through
# scripts/dev/isolated.sh with the nested socket only, hyprctl is read-only (scripts/nestctl -j clients/monitors) and the
# dispatcher calls (window move, focus) go through scripts/nestctl. Expected geometry: tests/compositor/titlebar_geometry.sh and the
# window.* tokens; the expected tones are the tokens' opacities of the ink, or of the accent the shell pushed, over the bar.
#
#   1 foot A (a third-party window), active, pointer away: one capsule at its inset, centred in the bar, its size the tokens'
#     (+-1 px), its fill and its outline the ink's at rest; the three symbols centred in their buttons (+-1 px), at their
#     spans, in the ink; no disc. The bar GF_TB_HEIGHT rows tall, its own colour down to its last row (no line under it),
#     flush with the window's left edge and the surface (no gap); its top corners rounded like the window,
#     decoration.rounding (17, ADR-0024 C-1: one radius for every window; the inset of the first fill pixels on the corner's
#     diagonal within 1 px of the drawn corner's 45-degree point, int(rounding x rounding_power / 2 x scale) x
#     (1 - 2^(-1/power)): 5 at 17, scale 1; a square corner gives 0-1); bar and content join square (no pixel of the
#     content's cut top corners differs from the content next to them)
#   2 pointer on A's close button: the capsule takes the accent, the button's disc is Terre with its white symbol, the two
#     others have no disc; pointer on the zoom button: its disc is the accent with the accent's text colour; between two
#     buttons: the accent and no disc; pointer away again: as 1
#   3 foot B opened and moved aside (A inactive): the outline only (no fill), the symbols dimmed; pointer on A's close
#     button: as 2
#   3b the light appearance (audit UX-06; plugin feature "appearance"): the dev settings file says "light", the shell pushes
#     it; A's bar and capsule in the light palette, inactive then active; back to dark: the dark bar again. The settings
#     file is restored at exit.
#   3c the controls on the right (windows.controlsSide; feature "capsule"): the same capsule, at the same inset from the
#     window's right side, the close button still its first; back to the left
#   4 Grassfield Settings (org.grassfield.Settings, when .dev/build/grassfield-settings exists): a window that draws its own
#     chrome (ADR-0015, tag grassfield-client-chrome): no plugin bar above it (0 rows of the bar colour), its own capsule of
#     the same size at window.capsuleInsetUnified from the surface's corner, its symbols centred, Terre under the pointer; the
#     window's corner radius as before; decoration.rounding (the global default; the same corner inset)
# Without grassfield-compositor (C2: nested-up.sh --no-plugin, or scripts/nestctl plugin unload): no titlebar; only the
# radii are measured, at the surface's own corners (the Lua config alone sets them).
# With the plugin in the dark appearance, the inner rim (FR57, ADR-0024 note 2026-11-03) is the frame's first device pixel:
# the bar's top row and the window's side column are the rim's (counted and expected), the bar is measured inside it, and
# a corner's first fill pixel on the diagonal may come one pixel further in.
# Every look waits for its state (a capture is taken again until it shows it, 6 s at most), never for a fixed time.
# Captures, 2x crops of the capsule and the corners, measurements: .dev/chrome/run-<timestamp>/.
# Exit: 0 PASS, 1 FAIL, 2 usage or environment error.
set -uo pipefail

root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
dev=$root/.dev
out=${CHROME_OUTPUT:-GF-REF}
# shellcheck source=../../scripts/dev/pidfile.sh
. "$root/scripts/dev/pidfile.sh"
# shellcheck source=titlebar_geometry.sh
. "$root/tests/compositor/titlebar_geometry.sh" || exit 2
# shellcheck source=capsule_look.sh
. "$root/tests/compositor/capsule_look.sh" || exit 2
dev_nested_target "$dev" || exit 2
sock=$DEV_NESTED_SOCK sig=$DEV_NESTED_SIG

for tool in jq foot grim magick python3; do
  command -v "$tool" >/dev/null || { echo "chrome: $tool not installed" >&2; exit 2; }
done

stamp=$(date +%Y%m%d-%H%M%S)
run=$dev/chrome/run-$stamp
mkdir -p "$run"
log=$run/run.log
say() { printf '%s %s\n' "$(date '+%H:%M:%S')" "$*" | tee -a "$log"; }
pointer() { timeout 20 "$root/scripts/dev/pointer.sh" output "$out" "$@" >>"$log" 2>&1; }
clients() { timeout 5 "$root/scripts/nestctl" -j clients; }
dispatch() { timeout 5 "$root/scripts/nestctl" dispatch "$1" >>"$log" 2>&1; }
rounding_of() { timeout 5 "$root/scripts/nestctl" getprop "address:$1" rounding 2>>"$log" | head -n 1; } # effective window rule value

# In a fresh nested session GF-REF appears a moment after nested-up (Hyprland creates it from its start callback): wait
# for it, bounded (10 s), instead of failing.
mon_w=""
for _ in $(seq 1 40); do
  read -r mon_x mon_y mon_w mon_h < <(timeout 5 "$root/scripts/nestctl" -j monitors | jq -r --arg o "$out" '.[] | select(.name == $o) | "\(.x) \(.y) \(.width) \(.height)"')
  [[ -n ${mon_w:-} ]] && break
  sleep 0.25
done
[[ -n ${mon_w:-} ]] || { echo "chrome: output $out not found (waited 10 s)" >&2; exit 2; }
plugin=0
HYPRLAND_INSTANCE_SIGNATURE=$sig timeout 5 hyprctl -j grassfield 2>/dev/null | jq -e '.features | index("decorations")' >/dev/null 2>&1 && plugin=1

pids=()
# The dev settings file of the nested shell (its GRASSFIELD_CONFIG_HOME), changed by step 3b and restored at exit.
settings_file=$dev/config/grassfield.json
settings_backup=$run/settings.backup
had_settings=0
[[ -f $settings_file ]] && { cp "$settings_file" "$settings_backup"; had_settings=1; }
# The appearance shown (the dev settings' default is dark): with the plugin, the dark one has the inner rim (FR57), one device
# pixel just inside the frame at scale 1 (the bar's first row, the window's side columns). The plugin draws it once the
# shell has pushed the appearance: in a session just started, wait for that push (15 s) before measuring.
look=dark
if ((plugin)); then
  for _ in $(seq 1 150); do
    grep -q "compositor setting appearance = " "$dev/shell.log" 2>/dev/null && break
    sleep 0.1
  done
fi
rim_px() { if ((plugin)) && [[ $look == dark ]]; then echo 1; else echo 0; fi; }
# The window's corner (config/hypr/grassfield/looknfeel.lua): Hyprland 0.56.2 draws CWindow::rounding() = rounding x
# rounding_power / 2 pt, cut to whole device pixels (scale 1 here), as a superellipse whose 45-degree point lies
# radius x (1 - 2^(-1/power)) from both edges. The first fill pixel on the diagonal is expected within 1 px of it.
lnf=$root/config/hypr/grassfield/looknfeel.lua
rounding=$(sed -n 's/^    rounding = \([0-9.]*\),.*/\1/p' "$lnf" | head -n 1)
rounding_power=$(sed -n 's/^    rounding_power = \([0-9.]*\),.*/\1/p' "$lnf" | head -n 1)
[[ -n $rounding && -n $rounding_power ]] || { echo "chrome: rounding not found in $lnf" >&2; exit 2; }
corner_at=$(awk -v r="$rounding" -v p="$rounding_power" 'BEGIN { printf "%d", int(r * p / 2) * (1 - 2 ^ (-1 / p)) + 0.5 }')
corner_lo=$((corner_at - 1)) corner_hi=$((corner_at + 1))
features() { HYPRLAND_INSTANCE_SIGNATURE=$sig timeout 5 hyprctl -j grassfield 2>/dev/null | jq -c '.features'; }
has_feature() { features | jq -e --arg f "$1" 'index($f)' >/dev/null 2>&1; }
set_dev_setting() { # <appearance|controlsSide> <value>: rewrite the dev settings file, wait for the shell's push to the plugin (10 s)
  local base=$root/config/defaults/grassfield.json n path='["appearance"]'
  [[ $1 == controlsSide ]] && path='["windows", "controlsSide"]'
  [[ -f $settings_file ]] && base=$settings_file
  mkdir -p "$dev/config"
  n=$(grep -c "compositor setting $1 = $2" "$dev/shell.log" 2>/dev/null)
  jq --argjson p "$path" --arg v "$2" 'setpath($p; $v)' "$base" >"$settings_file.tmp" && mv "$settings_file.tmp" "$settings_file"
  for _ in $(seq 1 100); do
    (($(grep -c "compositor setting $1 = $2" "$dev/shell.log" 2>/dev/null) > ${n:-0})) && return 0
    sleep 0.1
  done
  say "  the shell did not push $1 = $2 within 10 s"
}
cleanup() {
  local p
  for p in "${pids[@]}"; do dev_may_signal "$p" && kill "$p" 2>/dev/null; done
  "$root/scripts/nestctl" eval 'hl.config({ cursor = { invisible = false } })' >/dev/null 2>&1
  if ((had_settings)); then cp "$settings_backup" "$settings_file"; else rm -f "$settings_file"; fi
}
trap cleanup EXIT
# The pointer acts and is not drawn: its picture (an arrow, foot's text cursor) would lie across the symbols that are measured.
[[ $("$root/scripts/nestctl" eval 'hl.config({ cursor = { invisible = true } })' 2>&1) == ok ]] || { echo "chrome: the pointer's picture could not be hidden" >&2; exit 2; }

fail=0
check() { # <label> <0 = ok> <details>
  if [[ $2 == 0 ]]; then say "  $1: OK   ($3)"; else say "  $1: FAIL ($3)"; fail=1; fi
}
park() { pointer abs 24 540 sleep 400; }

geom() { # <title> -> "x y w h address", x/y relative to the output
  clients | jq -r --arg t "$1" --argjson mx "$mon_x" --argjson my "$mon_y" \
    '.[] | select(.title == $t) | "\(.at[0] - $mx) \(.at[1] - $my) \(.size[0]) \(.size[1]) \(.address)"' | head -n 1
}
geom_class() { # <class> -> "x y w h address"
  clients | jq -r --arg c "$1" --argjson mx "$mon_x" --argjson my "$mon_y" \
    '.[] | select(.class == $c) | "\(.at[0] - $mx) \(.at[1] - $my) \(.size[0]) \(.size[1]) \(.address)"' | head -n 1
}

capture() { # <name>: GF-REF -> $run/<name>.ppm and .png
  WAYLAND_DISPLAY=$sock grim -t ppm -o "$out" "$run/$1.ppm" 2>>"$log"
  magick "$run/$1.ppm" "$run/$1.png"
}

crops() { # <name> <x> <y> <w>: 2x crops (nearest neighbour) of the buttons and of both top corners of the window at x,y (surface)
  local name=$1 x=$2 y=$3 w=$4 top
  top=$((y - (plugin ? GF_TB_HEIGHT : 0)))
  magick "$run/$name.ppm" -crop "92x$((GF_TB_HEIGHT + 16))+$((x - 8))+$((top - 8))" +repage -filter point -resize 200% "$run/$name-buttons-2x.png"
  magick "$run/$name.ppm" -crop "48x$((GF_TB_HEIGHT + 24))+$((x - 8))+$((top - 8))" +repage -filter point -resize 400% "$run/$name-corner-left-4x.png"
  magick "$run/$name.ppm" -crop "48x$((GF_TB_HEIGHT + 24))+$((x + w - 40))+$((top - 8))" +repage -filter point -resize 400% "$run/$name-corner-right-4x.png"
}

palette_for Dark
controls_right=0
measure() { # <name> <x> <y> <w> [radius] [quiet] -> key=value lines in $run/<name>.txt, loaded into m[...]
  local name=$1 x=$2 y=$3 w=$4 bar=$GF_TB_HEIGHT mid=$GF_TB_MID opts=("${palette_opts[@]}" "rim=$(rim_px)") close=$GF_TB_CLOSE_X pitch=$((GF_TB_MIN_X - GF_TB_CLOSE_X))
  # The controls on the right (step 3c): the capsule has the same inset from the window's right side, close first in it.
  ((controls_right)) && close=$((w - GF_TB_ZOOM_X))
  [[ -n ${5:-} ]] && opts+=("radius=$5")
  # Without the plugin there is no titlebar: the corners are where the window's own content colour starts, sampled 16 px in
  # and 2 px down (inside the corner curve for radius 12 to 26, above the inset sidebar of Grassfield's apps).
  ((plugin)) || { bar=0 mid=0 opts+=("fill=$(magick "$run/$name.ppm" -format "%[hex:p{$((x + 16)),$((y + 2))}]" info: | cut -c1-6)"); }
  python3 -I "$root/tests/compositor/chrome_measure.py" "$run/$name.ppm" "$x" "$y" "$w" "$bar" "$close" "$((close + pitch))" "$((close + 2 * pitch))" "$mid" \
    "${opts[@]}" >"$run/$name.txt" 2>>"$log"
  unset m
  declare -gA m=()
  local k v
  while IFS='=' read -r k v; do m[$k]=$v; done <"$run/$name.txt"
  [[ ${6:-} == quiet ]] || say "  measured $name: $(tr '\n' ' ' <"$run/$name.txt")"
}

between() { # <value> <lo> <hi>
  awk -v v="$1" -v lo="$2" -v hi="$3" 'BEGIN { exit !(v >= lo && v <= hi) }'
}

# look <label> <name> <x> <y> <w> <left> <look and its argument...>: captures until the capsule has that look (6 s at most), then
# checks the look, the box and the symbols; the last capture is kept.
look() {
  local label=$1 name=$2 x=$3 y=$4 w=$5 left=$6 n ok=1 top
  shift 6
  top=$((y - GF_TB_MID - capsule_h / 2))
  for n in $(seq 1 12); do
    capture "$name"
    measure "$name" "$x" "$y" "$w" "${radius_arg:-}" quiet
    if "$@" && capsule_box_ok "$left" "$top" && symbols_ok "$left" "$top"; then ok=0; break; fi
    sleep 0.5
  done
  crops "$name" "$x" "$y" "$w"
  "$@"; check "$label: its tones" $? "$(seen); bar $bar_hex, at rest fill $rest_fill, edge $rest_edge, ink $ink_hex, dimmed $dim_ink; accent ${accent_hex:-none pushed}, hovered fill $hover_fill"
  capsule_box_ok "$left" "$top"; check "$label: one capsule of ${capsule_w}x$capsule_h at ($left,$top)" $? "${m[capsule_left]:-?}..${m[capsule_right]:-?} x ${m[capsule_top]:-?}..${m[capsule_bottom]:-?}"
  symbols_ok "$left" "$top"; check "$label: the three symbols in their buttons" $? "looked at $n time(s)"
  return "$ok"
}

# An app's own capsule (window.capsuleInsetUnified), on the app's own toolbar colour (sampled right of the capsule).
measure_app() { # <name> <x> <y> <w> -> m[...] as measure
  local name=$1 x=$2 y=$3 w=$4 bg first pitch unified
  unified=$(window_token capsuleInsetUnified)
  first=$((unified + $(window_token capsulePadding) + $(window_token capsuleButtonSize) / 2)) pitch=$(($(window_token capsuleButtonSize) + $(window_token capsuleGap)))
  bg=$(magick "$run/$name.ppm" -format "%[hex:p{$((x + unified + capsule_w + 6)),$((y + unified + capsule_h / 2))}]" info: | cut -c1-6)
  python3 -I "$root/tests/compositor/chrome_measure.py" "$run/$name.ppm" "$x" "$y" "$w" 0 "$first" "$((first + pitch))" "$((first + 2 * pitch))" \
    "$((-unified - capsule_h / 2))" "bar=$bg" "fill=$bg" "rim=$(rim_px)" >"$run/$name-app.txt" 2>>"$log"
  unset m
  declare -gA m=()
  local k v
  while IFS='=' read -r k v; do m[$k]=$v; done <"$run/$name-app.txt"
}

check_bar() { # <label>: the bar's colour down to the surface, no line in its last row;
  # in the dark appearance the rim's row along its top and its column along its side (FR57)
  local ok=0 rim
  rim=$(rim_px)
  ((m[rim_rows] == rim && m[bar_rows] + m[rim_rows] == GF_TB_HEIGHT && m[bar_bottom_gap] == 0 && m[bar_left_gap] == 0)) || ok=1
  ((rim == 0)) || ((${m[rim_left_rows]:-0} == ${m[rim_left_expected]:--1})) || ok=1
  check "$1: titlebar" "$ok" "${m[rim_rows]} rows of rim and ${m[bar_rows]} of bar colour (last row ${m[last_row_colour]}; expected $rim and $((GF_TB_HEIGHT - rim))), gaps: bottom row ${m[bar_bottom_gap]} px off the bar's colour, left column inside the rim ${m[bar_left_gap]} px; rim on the left side ${m[rim_left_rows]:--} of ${m[rim_left_expected]:--} px"
}

check_junction() { # <label>: no curve where the content meets the bar (the content's own pixels fill the cut corners)
  local ok=0
  ((${m[junction_left]:--1} == 0 && ${m[junction_right]:--1} == 0)) || ok=1
  check "$1: bar and content join square" "$ok" "pixels of the cut top corners that differ from the content: left ${m[junction_left]:-?}, right ${m[junction_right]:-?} (before the fix: 21 at radius 12, 98 at radius 26)"
}

check_corner() { # <label> <lo> <hi> <radius>
  if [[ ${m[background_ok]} != 1 ]]; then
    say "  $1: corner SKIP (background next to the corner too close to the bar colour: not measurable)"
    return
  fi
  local ok=0
  # The dark appearance's rim (FR57) lies on the curve, one device pixel: it moves the first fill pixels in by up to one.
  local hi=$(($3 + $(rim_px)))
  # The corner away from the capsule (the capsule lies across the diagonal of the one it is in); both without a titlebar.
  local side=corner_diag_right other=corner_diag
  ((controls_right)) && side=corner_diag other=corner_diag_right
  between "${m[$side]}" "$2" "$hi" || ok=1
  ((plugin)) || between "${m[$other]}" "$2" "$hi" || ok=1
  check "$1: corner radius $4" "$ok" "diagonal inset left ${m[corner_diag]} px, right ${m[corner_diag_right]} px (expected $2-$hi on the $([[ $side == corner_diag ]] && echo left || echo right)), radius about ${m[radius_estimate]}"
}

geom_wait() { # <title>: the window is there, at the same place and size twice in a row (30 s at most)
  local last="" now
  for _ in $(seq 1 120); do
    now=$(geom "$1")
    [[ -n $now && $now == "$last" ]] && return 0
    last=$now
    sleep 0.25
  done
  return 1
}
inset=$(window_token capsuleInsetTitlebar)

start_foot() { # <title>: pid in $started; the text cursor is hidden (DECTCEM): it sits in the corner the C2 check measures
  WAYLAND_DISPLAY=$sock setsid "$root/scripts/dev/isolated.sh" --name chrome foot --title "$1" -w 700x420 \
    -o colors-dark.background=d8d8d8 -o colors-light.background=d8d8d8 -o colors-dark.alpha=1 -o colors-light.alpha=1 \
    sh -c 'printf "\033[?25l"; exec sleep 600' >/dev/null 2>&1 </dev/null &
  started=$!
  pids+=("$started")
}

say "chrome: output $out ${mon_w}x${mon_h}, plugin $([[ $plugin == 1 ]] && echo loaded || echo 'NOT loaded (C2: titlebar checks skipped)'), geometry: bar $GF_TB_HEIGHT, buttons at $GF_TB_CLOSE_X/$GF_TB_MIN_X/$GF_TB_ZOOM_X, middle $GF_TB_MID"
park

# 1 foot A, active
start_foot gf-chrome-a
geom_wait gf-chrome-a || { say "chrome: setup error: window A not found"; exit 2; }
read -r ax ay aw ah a_addr < <(geom gf-chrome-a)
say "1 foot A ${aw}x${ah} at ($ax,$ay) (output px), class $(clients | jq -r --arg a "$a_addr" '.[] | select(.address == $a) | .class'), rounding (getprop) $(rounding_of "$a_addr")"
al=$((ax + inset))
park
if ((plugin)); then
  radius_arg=$(rounding_of "$a_addr")
  look "A active, pointer away" a-active "$ax" "$ay" "$aw" "$al" look_rest
  radius_arg=""
  check_bar "A"
  check_junction "A"
else
  capture a-active
  crops a-active "$ax" "$ay" "$aw"
  measure a-active "$ax" "$ay" "$aw" "$(rounding_of "$a_addr")"
fi
check_corner "A (third-party)" "$corner_lo" "$corner_hi" "$rounding"

if ((plugin)); then
  # 2 the pointer on the buttons and on none.
  pointer abs $((ax + GF_TB_CLOSE_X + 5)) $((ay - GF_TB_MID + 5)) sleep 200
  look "A, pointer on close" a-hover-close "$ax" "$ay" "$aw" "$al" look_hover close
  pointer abs $((ax + GF_TB_ZOOM_X + 5)) $((ay - GF_TB_MID + 5)) sleep 200
  look "A, pointer on zoom" a-hover-zoom "$ax" "$ay" "$aw" "$al" look_hover zoom
  pointer abs $((ax + GF_TB_ZOOM_X)) $((ay - GF_TB_MID + capsule_h / 2 - 1)) sleep 200
  look "A, pointer on the capsule's own edge, on no button" a-hover-edge "$ax" "$ay" "$aw" "$al" look_hover none
  park
  look "A, pointer away again" a-unhover "$ax" "$ay" "$aw" "$al" look_rest

  # 3 A inactive: foot B opened (centred, on top of A, focused), then moved to the lower right
  start_foot gf-chrome-b
  if geom_wait gf-chrome-b; then
    read -r bx by bw bh b_addr < <(geom gf-chrome-b)
    dispatch "hl.dsp.window.move({ x = $((mon_x + mon_w - bw - 60)), y = $((mon_y + mon_h - bh - 160)), window = 'address:$b_addr' })"
    dispatch "hl.dsp.focus({ window = 'address:$b_addr' })"
    active=""
    for _ in $(seq 1 30); do
      active=$(clients | jq -r '.[] | select(.focusHistoryID == 0) | .title')
      [[ $active == gf-chrome-b ]] && break
      sleep 0.2
    done
    say "3 foot B ${bw}x${bh} moved aside; active window: $active"
    [[ $active == gf-chrome-b ]]
    check "A inactive" $? "active: $active"
    park
    look "A inactive, pointer away" a-inactive "$ax" "$ay" "$aw" "$al" look_inactive
    pointer abs $((ax + GF_TB_CLOSE_X + 5)) $((ay - GF_TB_MID + 5)) sleep 200
    look "A inactive, pointer on close" a-inactive-hover "$ax" "$ay" "$aw" "$al" look_hover close
    park
  else
    check "foot B opened" 1 "window B not found"
  fi

  # 3b the light appearance (audit UX-06): the shell pushes it (feature "appearance") and every titlebar follows it
  say "3b light appearance: the titlebars follow it"
  if has_feature appearance; then
    set_dev_setting appearance light
    look=light
    palette_for Light
    park
    look "A inactive (light)" a-light "$ax" "$ay" "$aw" "$al" look_inactive
    check_bar "A (light)"
    dispatch "hl.dsp.focus({ window = 'address:$a_addr' })"
    look "A active (light)" a-light-active "$ax" "$ay" "$aw" "$al" look_rest
    # Over a dark wallpaper the corner is told from the bar here only.
    check_corner "A (light)" "$corner_lo" "$corner_hi" "$rounding"
    set_dev_setting appearance dark
    look=dark
    palette_for Dark
    look "A active (dark again)" a-dark-again "$ax" "$ay" "$aw" "$al" look_rest
    check_bar "A (dark again)"
  else
    check "3b: the plugin advertises \"appearance\"" 1 "features $(features)"
  fi

  # 3c the controls on the right
  say "3c the controls on the right side (windows.controlsSide)"
  if has_feature capsule; then
    set_dev_setting controlsSide right
    controls_right=1
    look "A, controls on the right" a-right "$ax" "$ay" "$aw" $((ax + aw - inset - capsule_w)) look_rest
    check_corner "A, its left corner" "$corner_lo" "$corner_hi" "$rounding"
    set_dev_setting controlsSide left
    controls_right=0
    look "A, controls back on the left" a-left-again "$ax" "$ay" "$aw" "$al" look_rest
  else
    check "3c: the plugin advertises \"capsule\"" 1 "features $(features)"
  fi
fi

# 4 Grassfield Settings
settings=$dev/build/grassfield-settings
if [[ -x $settings ]]; then
  bus=""
  [[ -f $dev/bus.address ]] && bus=$(<"$dev/bus.address")
  "$root/scripts/dev/isolated.sh" --name chrome --config-home "$dev/config" --state-home "$dev/state" -- \
    env WAYLAND_DISPLAY="$sock" DBUS_SESSION_BUS_ADDRESS="$bus" QT_QPA_PLATFORM=wayland QT_NO_XDG_DESKTOP_PORTAL=1 \
    QML_IMPORT_PATH="$root/ui:$dev/build/qml" GRASSFIELD_TRANSLATIONS_DIR="$dev/translations" GRASSFIELD_LANG=en \
    HYPRLAND_INSTANCE_SIGNATURE="$sig" "$settings" >>"$log" 2>&1 </dev/null &
  pids+=("$!")
  sx="" sw=""
  for _ in $(seq 1 120); do
    read -r sx sy sw sh s_addr < <(geom_class org.grassfield.Settings)
    [[ -n $sw ]] && break
    sleep 0.25
  done
  if [[ -n $sw ]]; then
    say "4 Settings ${sw}x${sh} at ($sx,$sy), rounding (getprop) $(rounding_of "$s_addr")"
    park
    if ((plugin)); then
      capture settings
      measure settings "$sx" "$sy" "$sw" "$(rounding_of "$s_addr")"
      ((${m[bar_rows]:-1} == 0))
      check "Settings (client chrome): no plugin bar above it" $? "${m[bar_rows]} rows of the plugin bar colour above the surface (expected 0)"
    fi
    # Its own capsule (grassfield-ui WindowControls, unified toolbar, ADR-0015), on the toolbar's own colour: the symbols and
    # Terre under the pointer. The app gets its pointer events and draws a moment later: looked at until it shows (6 s at most).
    unified=$(window_token capsuleInsetUnified)
    ok=1
    for _ in $(seq 1 12); do
      capture settings
      measure_app settings "$sx" "$sy" "$sw"
      capsule_box_ok $((sx + unified)) $((sy + unified)) && symbols_ok $((sx + unified)) $((sy + unified)) && { ok=0; break; }
      sleep 0.5
    done
    crops settings "$sx" "$sy" "$sw"
    check "Settings: its own capsule of ${capsule_w}x$capsule_h, $unified px from its corner, the symbols in their buttons" "$ok" "$(seen)"
    check_corner "Settings (org.grassfield.*)" "$corner_lo" "$corner_hi" "$rounding"
    pointer abs $((sx + unified + capsule_h / 2 + 5)) $((sy + unified + capsule_h / 2 + 5)) sleep 200
    ok=1
    for turn in $(seq 1 12); do
      capture settings-hover
      measure_app settings-hover "$sx" "$sy" "$sw"
      near "${m[close_disc]:-}" "$close_hex" && near "${m[close_ink]:-}" "$close_ink" 28 && ! near "${m[minimize_disc]:-}" "$close_hex" 24 && { ok=0; break; }
      pointer abs $((sx + unified + capsule_h / 2 + 4 + turn % 2)) $((sy + unified + capsule_h / 2 + 5)) sleep 200
    done
    crops settings-hover "$sx" "$((sy + (plugin ? GF_TB_HEIGHT : 0)))" "$sw" # the crop then starts at the surface top
    check "Settings, pointer on close: Terre and its white symbol, on that button only" "$ok" "looked $turn time(s); $(seen)"
    park
  else
    check "Settings opened" 1 "no org.grassfield.Settings window (see $log)"
  fi
else
  say "4 Settings: SKIP ($settings not built: apps/settings/build-direct.sh)"
fi

say "captures and crops: $run"
if ((fail)); then say "chrome: FAIL"; exit 1; fi
say "chrome: PASS"
exit 0
