#!/usr/bin/env bash
# "Change User…" in the Grassfield menu (ADR-0096, amendment 1), offscreen: the login screen for another person is asked for once the
# compositor holds this session's lock, never before, once per request. tests/security/change_user.d/probe.qml runs the REAL
# shell/security/lock/LockSwitchUser.qml under Quickshell with a stand-in of `timeout` first on PATH that writes down what it is asked
# to run, and the path of greetd's configuration pointed at a file of this run. Copies that ask too early, or keep a request a lock
# never served, are controls (they must FAIL). No greetd, no lock, no compositor.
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
  mkdir -p "$1/cfg/security/lock" "$1/bin" "$1/runtime" "$1/home"
  chmod 700 "$1/runtime"
  : >"$1/config.toml"
  cp shell/security/LockMachine.js "$1/cfg/security/"
  cp tests/security/change_user.d/probe.qml "$1/cfg/shell.qml"
  python3 -I - "$1" "${@:2}" <<'PY'
import sys
out, *change = sys.argv[1:]
text = open("shell/security/lock/LockSwitchUser.qml", encoding="utf-8").read()
for old, new in [("/run/grassfield-greetd/config.toml", out + "/config.toml")] + ([tuple(change)] if change else []):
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
  PATH="$dir/bin:$PATH" QT_QPA_PLATFORM=offscreen XDG_RUNTIME_DIR="$dir/runtime" HOME="$dir/home" CHANGE_USER_ACCOUNTS=$2 CHANGE_USER_STEPS=$3 \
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
run control-early 1 "control: a copy that does not wait for the lock is seen" "$two" "locking ask locking" 'if (root.lockState === "locked")
            root.ask();
    }

    onLockStateChanged' 'root.ask();
    }

    onLockStateChanged'
run control-lost 1 "control: a copy that keeps a request no lock served is seen" "$two" "locking ask unlocked locking locked" 'root.pending = false;' ''
wait_all
exit $fail
