# The capsule of the window's controls (cahier des charges R-4.1; docs/design-system.md, the Capsule component), as the scenarios that
# measure it expect it: sourced by tests/compositor/chrome.sh (the plugin's and an app's own) and gtk_lights.sh (GTK's), not a
# scenario itself. The expected sizes are the window.* tokens; the expected tones are the tokens' opacities of the ink, or of the
# accent the shell pushed last, over the bar (compositor/src/core/TitlebarLayout.cpp capsuleLook).
# Usage: . "$root/tests/compositor/capsule_look.sh" || exit 2   ($root: the repository root, $dev: its .dev)
# The functions read the associative array `m`, filled from the key=value lines of chrome_measure.py.

within() { # <value> <expected> <tolerance>: 0 when |value - expected| <= tolerance (hundredths; bash alone: called dozens of times a look)
  local v e t
  LC_ALL=C printf -v v '%.0f' "${1}e2" && LC_ALL=C printf -v e '%.0f' "${2}e2" && LC_ALL=C printf -v t '%.0f' "${3}e2" || return 1
  ((v - e <= t && e - v <= t))
}
# The palette the titlebar is measured against: the design tokens of the appearance shown (ui/tokens/tokens.json).
token_hex() { jq -r --arg k "$1" '.titlebar[$k].value' "$root/ui/tokens/tokens.json" | tr -d '#'; }
declare -A window_tokens=()
while IFS='=' read -r k v; do window_tokens[$k]=$v; done < <(jq -r '.window | to_entries[] | select(.value.value != null) | "\(.key)=\(.value.value)"' "$root/ui/tokens/tokens.json")
unset k v
window_token() { [[ -n ${window_tokens[$1]:-} ]] && echo "${window_tokens[$1]}"; }
capsule_w=$(($(window_token capsuleButtonSize) * 3 + $(window_token capsuleGap) * 2 + $(window_token capsulePadding) * 2))
capsule_h=$(window_token capsuleHeight)
over() { # <under rrggbb> <over rrggbb> <opacity> -> rrggbb
  python3 -I -c 'import sys
u, o, a = sys.argv[1], sys.argv[2], float(sys.argv[3])
print("".join("%02x" % round(int(u[i:i+2], 16) + (int(o[i:i+2], 16) - int(u[i:i+2], 16)) * a) for i in (0, 2, 4)))' "$1" "$2" "$3"
}
near() { # <rrggbb> <rrggbb> [tolerance 6]: every channel within the tolerance
  local i d t=${3:-6}
  [[ $1 =~ ^[0-9a-fA-F]{6}$ && $2 =~ ^[0-9a-fA-F]{6}$ ]] || return 1
  for i in 0 2 4; do
    d=$((16#${1:i:2} - 16#${2:i:2}))
    ((d <= t && d >= -t)) || return 1
  done
}
palette_for() { # <dark|light> [bar rrggbb] [ink rrggbb]: the bar and the ink (the titlebar's tokens, or the ones given) and the capsule's tones of the appearance; the accent is the one the shell pushed last
  local a=${1^}
  bar_hex=${2:-$(token_hex "background$a")} ink_hex=${3:-$(token_hex "title$a")}
  palette_opts=("bar=$bar_hex")
  rest_fill=$(over "$bar_hex" "$ink_hex" "$(window_token "capsuleFillOpacity$a")")
  rest_edge=$(over "$bar_hex" "$ink_hex" "$(window_token capsuleOutlineOpacity)") idle_edge=$rest_edge
  dim_ink=$(over "$bar_hex" "$ink_hex" "$(window_token capsuleInactiveGlyphOpacity)")
  read -r accent_hex accent_text < <(sed -n 's/.*compositor setting accentColors = #\([0-9a-fA-F]\{6\}\),#\([0-9a-fA-F]\{6\}\),.*/\1 \2/p' "$dev/shell.log" | tail -n 1)
  hover_fill=$(over "$bar_hex" "${accent_hex:-000000}" "$(window_token capsuleHoverTintOpacity)")
}
close_hex=$(window_token closeColor | tr -d '#') close_ink=$(window_token capsuleCloseGlyph | tr -d '#')

# The capsule's box and symbols: <label> <left edge> <top edge>, px of the output.
capsule_box_ok() {
  within "${m[capsule_left]:--1}" "$1" 1 && within "${m[capsule_right]:--1}" $(($1 + capsule_w)) 1 &&
    within "${m[capsule_top]:--1}" "$2" 1 && within "${m[capsule_bottom]:--1}" $(($2 + capsule_h)) 1
}
symbols_ok() { # <left edge> <top edge>: each symbol centred in its button, at its span (+-2: the stroke's round caps and edges)
  local name ex span i=0 cy
  cy=$(awk -v t="$2" -v h="$capsule_h" 'BEGIN { print t + h / 2 }')
  for name in close minimize zoom; do
    ex=$(awk -v l="$1" -v p="$(window_token capsulePadding)" -v b="$(window_token capsuleButtonSize)" -v g="$(window_token capsuleGap)" -v i="$i" 'BEGIN { print l + p + b / 2 + i * (b + g) }')
    case $name in close) span=$(window_token capsuleCloseSpan) ;; minimize) span=$(window_token capsuleMinimizeSpan) ;; zoom) span=$(window_token capsuleZoomSpan) ;; esac
    within "${m[${name}_cx]:--1}" "$ex" 1 && within "${m[${name}_cy]:--1}" "$cy" 1 && within "${m[${name}_w]:-0}" "$(awk -v s="$span" 'BEGIN { print s + 1 }')" 2 || return 1
    [[ $name == minimize ]] || within "${m[${name}_h]:-0}" "$(awk -v s="$span" 'BEGIN { print s + 1 }')" 2 || return 1
    i=$((i + 1))
  done
  ((${m[minimize_h]:-9} <= 4)) # a bar, not a box
}
discs_ok() { # <button with a disc, or none> <its colour>: the others show the capsule's fill
  local name
  for name in close minimize zoom; do
    if [[ $name == "$1" ]]; then near "${m[${name}_disc]:-}" "$2" || return 1; else near "${m[${name}_disc]:-}" "${m[fill]:-}" 4 || return 1; fi
  done
}
seen() { echo "capsule ${m[capsule_left]:-?}..${m[capsule_right]:-?} x ${m[capsule_top]:-?}..${m[capsule_bottom]:-?}, fill ${m[fill]:-?}, edge ${m[edge]:-?}; close (${m[close_cx]:-?},${m[close_cy]:-?}) ${m[close_w]:-?}x${m[close_h]:-?} ${m[close_ink]:-?} on ${m[close_disc]:-?}; minimize (${m[minimize_cx]:-?},${m[minimize_cy]:-?}) ${m[minimize_w]:-?}x${m[minimize_h]:-?} ${m[minimize_ink]:-?} on ${m[minimize_disc]:-?}; zoom (${m[zoom_cx]:-?},${m[zoom_cy]:-?}) ${m[zoom_w]:-?}x${m[zoom_h]:-?} ${m[zoom_ink]:-?} on ${m[zoom_disc]:-?}"; }
inks_ok() { near "${m[close_ink]:-}" "$1" "${2:-28}" && near "${m[minimize_ink]:-}" "$1" "${2:-28}" && near "${m[zoom_ink]:-}" "$1" "${2:-28}"; }
# The looks (compositor/src/core/TitlebarLayout.cpp capsuleLook). An anti-aliased stroke of 1.4 px does not always hold a pixel of
# its full colour: the ink is looked for within 28 levels, the flat tones within 6.
look_rest() { near "${m[fill]:-}" "$rest_fill" && near "${m[edge]:-}" "$rest_edge" && discs_ok none "" && inks_ok "$ink_hex"; }
look_inactive() { near "${m[fill]:-}" "$bar_hex" 3 && near "${m[edge]:-}" "$idle_edge" && discs_ok none "" && inks_ok "$dim_ink"; }
look_hover() { # <close|minimize|zoom|none>
  near "${m[fill]:-}" "$hover_fill" || return 1
  case $1 in
    close) discs_ok close "$close_hex" && near "${m[close_ink]:-}" "$close_ink" 28 ;;
    none) discs_ok none "" ;;
    *) discs_ok "$1" "$accent_hex" && near "${m[${1}_ink]:-}" "$accent_text" 28 ;;
  esac
}
