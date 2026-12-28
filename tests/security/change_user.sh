#!/usr/bin/env bash
# "Change User…" in the Grassfield menu (ADR-0096, amendment 1), offscreen: the login screen for another person is asked for once the
# compositor holds this session's lock, never before, once per request. tests/security/change_user.d/probe.qml runs the REAL
# shell/security/lock/LockSwitchUser.qml under Quickshell with a stand-in of `timeout` first on PATH that writes down what it is asked
# to run, the path of greetd's configuration pointed at a file of this run, and the request's patience made 0.4 s. Copies that ask too
# early, that wait for ever, or that ask while the computer goes to sleep are controls (they must FAIL). No greetd, no lock, no compositor.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root"
unset QT_QPA_PLATFORMTHEME
command -v qs >/dev/null || { echo "SKIP: change_user needs Quickshell (qs): NOT VERIFIED"; exit 0; }
mkdir -p "$root/.dev"
tmp=$(mktemp -d "$root/.dev/change-user.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fail=0
two=$'root:x:0:0::/root:/bin/bash\nana:x:1000:1000:Ana:/home/ana:/bin/bash\nben:x:1001:1001:Ben:/home/ben:/bin/bash'
one=$'root:x:0:0::/root:/bin/bash\nana:x:1000:1000:Ana:/home/ana:/bin/bash\nd:x:1002:1002::/:/usr/bin/nologin'

tree() { # <dir> [<find> <replace>]
  mkdir -p "$1/cfg/security/lock" "$1/cfg/lib" "$1/bin" "$1/runtime" "$1/home"
  chmod 700 "$1/runtime"
  : >"$1/config.toml"
  cp shell/security/LockMachine.js "$1/cfg/security/"
  cp shell/lib/RunMode.js "$1/cfg/lib/"
  cp shell/security/lock/RealTimer.qml "$1/cfg/security/lock/"
  cp tests/security/change_user.d/probe.qml "$1/cfg/shell.qml"
  python3 -I - "$1" "${@:2}" <<'PY'
import sys
out, *change = sys.argv[1:]
text = open("shell/security/lock/LockSwitchUser.qml", encoding="utf-8").read()
for old, new in [("/run/grassfield-greetd/config.toml", out + "/config.toml"), ("patienceMs: 15000", "patienceMs: 400")] + ([tuple(change)] if change else []):
    if text.count(old) != 1:
        sys.exit("change_user.sh: not once in LockSwitchUser.qml: " + old)
    text = text.replace(old, new)
open(out + "/cfg/security/lock/LockSwitchUser.qml", "w", encoding="utf-8").write(text)
PY
  printf '#!/bin/sh\necho "$*" >>"%s/asked"\n' "$1" >"$1/bin/timeout"
  chmod +x "$1/bin/timeout"
}

asked() { # <name> <accounts> <steps> [<find> <replace>]: how many times the login screen was asked for, or why it is not known
  local dir=$tmp/$1
  tree "$dir" "${@:4}"
  : >"$dir/asked"
  env -u GRASSFIELD_SESSION GRASSFIELD_DEV="${DEV:-}" PATH="$dir/bin:$PATH" QT_QPA_PLATFORM=offscreen XDG_RUNTIME_DIR="$dir/runtime" HOME="$dir/home" CHANGE_USER_ACCOUNTS="$2" CHANGE_USER_STEPS="$3" \
    /usr/bin/timeout -k 2 20 qs -n -p "$dir/cfg" >"$dir/out" 2>&1 </dev/null || true
  if ! grep -q "PROBE offered" "$dir/out"; then
    echo "no answer"
  elif [[ -s $dir/asked ]] && [[ $(sort -u "$dir/asked") != "-k 2 40 systemctl --no-ask-password start grassfield-switch-user.service" ]]; then
    echo "another command"
  else
    wc -l <"$dir/asked"
  fi
}

expect() { # <name> <want> <what> <accounts> <steps> [<find> <replace>]
  local got
  got=$(asked "$1" "${@:4}")
  if [[ $got == "$2" ]]; then echo "PASS: $3"; else echo "FAIL: $3 (asked: $got, wanted: $2)"; sed 's/^/  /' "$tmp/$1/out" | tail -5; return 1; fi
}

jobs=()
run() { expect "$@" & jobs+=($!); }
wait_all() { for j in "${jobs[@]}"; do wait "$j" || fail=1; done; jobs=(); }
run early 0 "nothing is asked for while the lock is only being acquired" "$two" "locking ask locking locking"
run held 1 "the login screen is asked for once the compositor holds the lock" "$two" "locking ask locked locked"
run already 1 "in a session that is locked already it is asked for at once" "$two" "locked ask locked"
wait_all
run spent 1 "one request, one login screen: the next lock asks for none" "$two" "locking ask locked unlocked locking locked"
run lost 0 "a lock that never came to hold forgets the request" "$two" "locking ask unlocked locking locked"
run alone 0 "with one account nothing is asked for" "$one" "locking ask locked"
wait_all
run late 0 "a lock that comes to hold too late asks for nothing" "$two" "locking ask wait locked"
run again 0 "and so does the next one that comes too late" "$two" "locking ask wait locked unlocked locking ask wait locked"
run sleep 0 "a computer that goes to sleep forgets the request" "$two" "locking ask held locked free"
run away 1 "a second request while another console is on the screen asks for nothing more" "$two" "locked ask wait held ask free"
wait_all
DEV=1 run dev 0 "in a development session the real computer's screen is left alone" "$two" "locked ask locked"
run control-early 1 "control: a copy that does not wait for the lock is seen" "$two" "locking ask locking" 'else
            root.pending = true;' 'else
            root.ask();'
run control-late 1 "control: a copy that waits for ever is seen" "$two" "locking ask wait locked" 'patience.restart();' ';'
wait_all
run control-sleep 1 "control: a copy that forgets nothing for a sleep is seen" "$two" "locking ask held locked free" 'if (root.held)
            root.pending = false;' ''
wait_all
exit $fail
