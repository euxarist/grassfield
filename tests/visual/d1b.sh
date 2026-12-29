#!/usr/bin/env bash
# The captures of gate D1b, the blind test (docs/testing/d1-protocol.md), and the page that shows them to each person.
# Run as a BARE command on the reference machine: it starts and stops its own nested session, never the real one.
#
#   tests/visual/d1b.sh [--lang fr|en]      French by default: the language of the people asked
#
# At 1920 x 1080, scale 1.25, in the settings a new account starts with: the desktop, a window of Files, the Overview (three named
# desktops, four windows, one of them minimized) and the In Progress capsule. Four sets: dark, the one the verdict is about, and light,
# each with the Dock as a horizon line and as a shelf.
# Result: .dev/d1b/, the captures and `montrer.html`, to open in a browser: it shows each capture 3 or 5 seconds, times the answers, and
# ends with the table to paste into the report. Nothing in it comes from or goes to the network.
# Exit: 0 every capture was taken; 1 one was not (it is named, and the page leaves its set out); 2 something is not built.
export GRASSFIELD_REF_SCALE=1.25
lang=fr
while (($#)); do
  case $1 in
    --lang) lang=${2:?--lang needs fr or en}; shift 2 ;;
    -h | --help) sed -n '2,13p' "$0"; exit 0 ;;
    *) echo "d1b: unknown option $1" >&2; exit 2 ;;
  esac
done
[[ $lang == fr || $lang == en ]] || { echo "d1b: --lang needs fr or en" >&2; exit 2; }
export VISUAL_LANG=$lang
source "$(dirname "$0")/lib.sh"
# Without them the captures would show windows without a title bar, or none: not what people are asked about.
[[ -x $VS_DEV/build/grassfield-files ]] || { echo "d1b: build Files first: apps/files/build-direct.sh" >&2; exit 2; }
vs_plugin_expected || { echo "d1b: build the compositor plugin first: just plugin-build" >&2; exit 2; }
out=$VS_DEV/d1b
rm -rf "$out"
mkdir -p "$out"
trap 'vs_kill_clients; "$VS_ROOT/scripts/dev/nested-down.sh" >/dev/null 2>&1 || true' EXIT

# d1b_shot SET NAME: the reference output as it is, in that set.
d1b_shot() {
  VS_SHOTS=$out/$1 vs_capture "$2" >/dev/null && mv "$out/$1/$2.$lang.png" "$out/$1/$2.png" && echo "d1b: $1/$2"
}

# The names of three desktops, as a person gives them in the Overview.
d1b_names() {
  local cfg=$VS_DEV/config/grassfield.json one=Courrier two=Voyage three=Photos
  [[ $lang == en ]] && one=Mail two=Trip
  mkdir -p "${cfg%/*}"
  [[ -s $cfg ]] || echo '{"version":1}' >"$cfg"
  jq --arg a "$one" --arg b "$two" --arg c "$three" '.desktops.names = [{id: 2, name: $a}, {id: 3, name: $b}, {id: 4, name: $c}]' "$cfg" >"$cfg.new" && mv "$cfg.new" "$cfg"
}
d1b_go() { "$VS_ROOT/scripts/nestctl" dispatch "hl.dsp.focus({ workspace = \"$1\" })" >/dev/null; sleep 1; }
d1b_minimize() { # d1b_minimize TITLE: that window goes into the Dock, as its button does it
  local address
  address=$("$VS_ROOT/scripts/nestctl" clients -j | jq -er --arg t "$1" 'first(.[] | select(.title == $t) | .address)') || return 1
  "$VS_ROOT/scripts/nestctl" dispatch "hl.plugin.grassfield.minimize(\"$address\")" >/dev/null
  vs_must "$1 minimized" d1b_is_minimized "$address"
}
d1b_is_minimized() { "$VS_ROOT/scripts/nestctl" clients -j | jq -e --arg a "$1" 'any(.[]; .address == $a and .workspace.name == "special:minimized")'; }

d1b_desktop() { d1b_shot "$1" 1-bureau; }
d1b_window() {
  vs_spawn "$VS_DEV/build/grassfield-files" "$VS_FILES" && vs_wait_clients 1 && sleep 2 && d1b_shot "$1" 2-fenetre
}
d1b_capsule() {
  local title="Copying 3 items to “Docs”"
  [[ $lang == fr ]] && title="Copie de 3 éléments vers « Docs »"
  vs_ipc menubar ongoingTest transfer "$title" 0.6 >/dev/null && vs_sleep 1 && vs_ipc menubar ongoingTest transfer "$title" 1 >/dev/null \
    && vs_ipc menubar ongoingTestEnd >/dev/null && vs_sleep 0.3 && VS_SETTLE=0.5 d1b_shot "$1" 4-capsule
}
d1b_overview() {
  d1b_names && vs_foot 'Billets' 60x16 && vs_wait_clients 2 && d1b_go 3 && vs_foot 'Itinéraire' 70x18 && vs_wait_clients 3 \
    && vs_foot 'Budget' 50x12 && vs_wait_clients 4 && d1b_minimize Budget && d1b_go 4 && d1b_go 2 && vs_ipc overview open >/dev/null \
    && VS_SETTLE=3 d1b_shot "$1" 3-overview
}

status=0
for appearance in dark light; do
  for form in horizon shelf; do
    set_name=$([[ $appearance == dark ]] && echo sombre || echo clair)-$([[ $form == horizon ]] && echo horizon || echo etagere)
    mkdir -p "$out/$set_name"
    vs_session "$lang" && vs_reset "$appearance" && vs_ipc dock form "$form" >/dev/null && vs_sleep 1 || { echo "d1b: the session did not start" >&2; exit 1; }
    for step in desktop capsule window overview; do # the capsule before a window is open: its capture is that of the desktop
      "d1b_$step" "$set_name" || { echo "d1b: NOT TAKEN: $step of $set_name" >&2; status=1; }
    done
    vs_ipc overview close >/dev/null || true
    vs_kill_clients
  done
done

cp -r "$VS_ROOT/branding/brandkit-proposal" "$out/planche"
sets=$(cd "$out" && for d in clair-* sombre-*; do [[ $(find "$d" -name '*.png' | wc -l) == 4 ]] && printf '"%s",' "${d%/}"; done)
sed "s|/\*SETS\*/|${sets%,}|; s|/\*BUILD\*/|$(<"$VS_ROOT/VERSION") $(git -C "$VS_ROOT" rev-parse --short HEAD)|" "$VS_HERE/d1b.html" >"$out/montrer.html"
(cd "$out" && find . -path ./planche -prune -o -name '*.png' -print0 | sort -z | xargs -0 sha256sum) >"$out/empreintes.txt"
echo "d1b: open $out/montrer.html in a browser, full screen (F11)"
exit $status
