#!/usr/bin/env bash
# What closing the lid does (Settings > Battery, Q-170; docs/specs/security.md "Lid"): the real LidChoice (shell/services) offscreen, with
# stand-ins for systemd-inhibit and for logind's answers (tests/shell/lid_choice.d/probe.qml).
#  - logind's lock on the lid is held for "Stay on" alone, for the power source in use, and given back at once when either changes;
#  - "Stay on" on battery alone is held on the adapter already, where logind leaves the computer on: unplugged, there is no time to take it;
#  - and only while this person's session is the one on the screen: at the login screen or in another person's session it is given back;
#  - it is the lid's lock and no other: sleep, idle and the power key are never held;
#  - the choice said to grassfield-lid (IPC "lid choice") is the one for the power source in use, said once that source is known, and without
#    a settings file too (there is none here);
#  - what logind does on the adapter is asked again when it did not answer;
#  - a shell that is killed leaves nothing held;
#  - in a dev session nothing is held at all; and nothing under shell/security/ knows this choice (the lid locks the session either way).
# No compositor, no bus. Plain shell test: PASS/FAIL lines, non-zero on failure.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root"
unset QT_QPA_PLATFORMTHEME
mkdir -p "$root/.dev"
tmp=$(mktemp -d "$root/.dev/lid-choice.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fail=0
verdict() { # <0|1> <what>
  if [[ $1 == 0 ]]; then echo "PASS: $2"; else
    echo "FAIL: $2"
    fail=1
  fi
}

mkdir -p "$tmp/runtime" "$tmp/home" "$tmp/cfg"
chmod 700 "$tmp/runtime"
for entry in shell/*; do
  name=$(basename "$entry")
  [[ $name == shell.qml || $name == security.qml || $name == services ]] || ln -s "$root/$entry" "$tmp/cfg/$name"
done
cp -a shell/services "$tmp/cfg/services"
python3 -I - "$tmp/cfg/services" <<'PY'
import sys
base = sys.argv[1]
for name, old, new in (
    ("LidChoice.qml", "Logic.choice(Battery.present, Battery.onBattery, Settings.energyLidOnBattery, Settings.energyLidOnPower)",
     "Logic.choice(true, root.tOnBattery, root.tChoice, root.tOnPower)"),
    ("LidChoice.qml", "Logic.holds(Battery.present, Battery.onBattery, Settings.energyLidOnBattery, Settings.energyLidOnPower, ",
     "Logic.holds(true, root.tOnBattery, root.tChoice, root.tOnPower, "),
    ("LidChoice.qml", 'Settings.energyLidOnBattery === "stay" || Settings.energyLidOnPower === "stay"', 'root.tChoice === "stay" || root.tOnPower === "stay"'),
    ("LidChoice.qml", "    property bool held: false\n",
     "    property bool held: false\n    property bool tOnBattery: false\n    property bool tKnown: false\n    property string tChoice: \"sleep\"\n    property string tOnPower: \"sleep\"\n"),
    ("LidChoice.qml", "Battery.device !== null && Battery.device.ready", "root.tKnown"),
    ("LidLogic.js", "var AGAIN_MS = 5000;", "var AGAIN_MS = 300;"),
):
    text = open(f"{base}/{name}").read()
    if text.count(old) != 1:
        sys.exit(f"{name}: not there exactly once: {old}")
    open(f"{base}/{name}", "w").write(text.replace(old, new))
PY
cp tests/shell/lid_choice.d/probe.qml "$tmp/cfg/shell.qml"
# As systemd-inhibit: the options, then the program it runs while it holds the lock; ended by TERM, the lock goes.
cat >"$tmp/inhibit" <<EOF
#!/bin/bash
echo "start \$*" >>"$tmp/calls"
trap 'echo end >>"$tmp/calls"; exit 0' TERM
while [[ \${1:-} == --* ]]; do shift; done
"\$@" <&0 &
wait \$!
echo end >>"$tmp/calls"
EOF
chmod +x "$tmp/inhibit"
# logind: who is on the screen (the number in front), and the seat's changes, as gdbus writes them (seat).
mkdir "$tmp/bin"
cat >"$tmp/bin/loginctl" <<EOF
#!/bin/bash
[[ \$* == *ActiveSession* ]] && { echo 4; exit 0; }
cat "$tmp/front"
EOF
cat >"$tmp/bin/gdbus" <<EOF
#!/bin/bash
[[ \$* == *"/org/freedesktop/login1/seat/seat0" ]] || exit 1
echo "The name org.freedesktop.login1 is owned by :1.5"
exec tail -n 0 -F "$tmp/seat" 2>/dev/null
EOF
# logind's own rule on the power adapter, as Omarchy sets it; the first question has no answer.
cat >"$tmp/bin/busctl" <<EOF
#!/bin/bash
[[ -e "$tmp/asked" ]] || { : >"$tmp/asked"; exit 1; }
[[ \$* == *"HandleLidSwitchExternalPower HandleLidSwitch" ]] && printf 's "ignore"\ns "suspend"\n'
EOF
chmod +x "$tmp"/bin/*
id -u >"$tmp/front"
: >"$tmp/seat"
: >"$tmp/calls"
qs=$(command -v qs)
run() { # <stand-in, or ""> <log>
  env -u WAYLAND_DISPLAY -u HYPRLAND_INSTANCE_SIGNATURE -u DISPLAY -u DBUS_SESSION_BUS_ADDRESS -u GRASSFIELD_SESSION \
    PATH="$tmp/bin:$PATH" GRASSFIELD_DEV=1 GRASSFIELD_LID_INHIBIT_CMD="$1" LID_CHOICE_CALLS="$tmp/calls" LID_CHOICE_FRONT="$tmp/front" LID_CHOICE_SEAT="$tmp/seat" HOME="$tmp/home" XDG_RUNTIME_DIR="$tmp/runtime" \
    XDG_CACHE_HOME="$tmp/home/.cache" GRASSFIELD_STATE_HOME="$tmp/home/state" GRASSFIELD_CONFIG_HOME="$tmp/home/config" \
    QT_QPA_PLATFORM=offscreen QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml" GRASSFIELD_LANG=en \
    timeout 60 "$qs" -p "$tmp/cfg" --no-color >"$2" 2>&1 &
  runner=$!
  for ((i = 0; i < 400; i++)); do
    grep -qE "lid-choice: (PASS|FAIL)" "$2" 2>/dev/null && break
    kill -0 "$runner" 2>/dev/null || break
    sleep 0.1
  done
}
run "$tmp/inhibit" "$tmp/log"
out=$(grep -m1 -oE "lid-choice: (PASS|FAIL).*" "$tmp/log" || echo "no verdict ($(grep -E 'ERROR|WARN' "$tmp/log" | head -n 3 | tr '\n' ' '))")
[[ $out == "lid-choice: PASS" ]] && ok=0 || ok=1
verdict "$ok" "the lid is held for Stay on alone, for the power source in use ($out)"
# Held now; the shell is killed.
[[ $(tail -n 1 "$tmp/calls") == start* ]] && ok=0 || ok=1
verdict "$ok" "held when the shell is about to die"
pkill -KILL -P "$runner" 2>/dev/null || true
wait "$runner" 2>/dev/null || true
for ((i = 0; i < 50; i++)); do
  [[ $(tail -n 1 "$tmp/calls") == end ]] && break
  sleep 0.1
done
[[ $(tail -n 1 "$tmp/calls") == end ]] && ok=0 || ok=1
verdict "$ok" "a shell that is killed leaves nothing held"
others=$(grep '^start' "$tmp/calls" | grep -vE '^start --what=handle-lid-switch --mode=block --who=Grassfield --why=' || true)
[[ -s $tmp/calls && -z $others ]] && ok=0 || ok=1
verdict "$ok" "the lid's lock and no other${others:+: $others}"

# A dev session without a stand-in holds nothing: the same choices, and no program is started.
: >"$tmp/calls"
run "" "$tmp/log2"
grep -q "nothing is held by default" "$tmp/log2" && ok=1 || ok=0
grep -q "the adapter's choice holds the lid on the adapter" "$tmp/log2" || ok=1
grep -q "stays on with the lid closed" "$tmp/log2" && ok=1
kill "$runner" 2>/dev/null || true
wait "$runner" 2>/dev/null || true
verdict "$ok" "a dev session never holds the lid of the computer it runs on"

grep -rqi 'lidchoice\|energyLid\|energy\.lidOn' shell/security shell/security.qml && ok=1 || ok=0
verdict "$ok" "the lock knows nothing of this choice"
grep -q 'LidChoice\.held' shell/shell.qml && ok=0 || ok=1
verdict "$ok" "shell.qml starts it"
exit "$fail"
