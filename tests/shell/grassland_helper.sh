#!/usr/bin/env bash
# grassland-helper, the WHOLE script in its own order, against stub pacman, pacman-conf, logger, systemd-run and systemd-inhibit programs and a
# fake root (docs/specs/grassland.md GL16 to GL21, GL37; ADR-0108): the copy has only its fixed places replaced, as
# tests/shell/store_helper_e2e.sh does for its sibling. Its list of what is never removed is the sibling's, word for word, and answers the
# same vectors as the C++ rule. Nothing is installed or removed: the stubs write a line. The real root, sudo and pacman:
# tests/integration/grassland.sh, in a container.
#   tests/shell/grassland_helper.sh [HELPER]
set -uo pipefail
umask 022 # the helper refuses a folder others may write in, whatever the umask this test is started with
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
helper=${1:-$root/packaging/store/grassland-helper}
sibling=$root/packaging/store/grassfield-store-helper
fails=0
ok() { echo "PASS: $*"; }
bad() { echo "FAIL: $*"; fails=$((fails + 1)); }
expect() { local what=$1; shift; if "$@"; then ok "$what"; else bad "$what"; fi; }

work=$(mktemp -d "${TMPDIR:-/tmp}/grassland-helper.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT

# The rule both root programs keep: the same text, the comments apart.
for f in denied gf_optional_names; do
  mine=$(sed -n "/^$f() {/,/^}/p" "$helper" | grep -v '^ *#')
  theirs=$(sed -n "/^$f() {/,/^}/p" "$sibling" | grep -v '^ *#')
  [[ -n $mine && $mine == "$theirs" ]] && ok "$f() is grassfield-store-helper's" || bad "$f() differs from grassfield-store-helper's"
done
sed -n '/^denied() {/,/^}/p' "$helper" >"$work/denied.sh"
out=$(python3 -I - "$work/denied.sh" "$root/tests/fixtures/store/removal-vectors.json" 2>&1 <<'PY'
import json, subprocess, sys
fn, vec = sys.argv[1], json.load(open(sys.argv[2]))
script = "declare -A omarchy=() hold=() gfopt=()\n"
for table, key in (("gfopt", "gfOptional"), ("omarchy", "omarchyLists"), ("hold", "holdPkg")):
    script += "".join("%s[%s]=1\n" % (table, n) for n in vec[key])
script += open(fn).read() + 'while IFS= read -r n; do if denied "$n"; then echo "$n denied"; else echo "$n allowed"; fi; done\n'
names = [c["name"] for c in vec["cases"]]
got = subprocess.run(["bash", "-c", script], input="\n".join(names) + "\n", capture_output=True, text=True).stdout.split("\n")
wrong = [c["name"] for c, line in zip(vec["cases"], got) if line != "%s %s" % (c["name"], "allowed" if c["protection"] == "none" else "denied")]
print("%d vectors, wrong: %s" % (len(names), " ".join(wrong) or "none"))
PY
)
[[ $out == *'wrong: none' ]] && ok "the vectors of the C++ rule: $out" || bad "vectors: $out"

stub=$work/stub run=$work/run lists=$work/omarchy calls=$work/calls.log db=$work/db
mkdir -p "$stub" "$run" "$lists" "$db" "$work/cache"
printf 'btop\nchromium\n' >"$lists/omarchy-base.packages"
: >"$lists/omarchy-other.packages"
# Installed: gl-app (asked for), gl-dep (a dependency), gl-old, gl-front (needs what gl-old provides, when a test says so), gl-sql (in
# conflict with "sql"), hyprland. The repositories have them, and gl-new, gl-held, gl-up, gl-swap and gl-beside (in conflict with gl-old, one
# with gl-user too), gl-maria (provides sql), gl-else (provides what gl-old does).
cat >"$stub/pacman" <<EOF
#!/bin/bash
echo "pacman \$*" >>"$calls"
names() { while ((\$#)) && [[ \$1 != -- ]]; do shift; done; shift; printf '%s\n' "\$@"; }
case "\$1" in
  -Qu) [[ -e $work/unfinished ]] && echo 'glibc 1 -> 2'; echo 'gl-held 1-1 -> 2-1 [ignored]' ;;
  -Q) printf '%s\n' 'gl-app 1-1' 'gl-dep 1-1' 'gl-old 1-1' 'gl-held 1-1' 'hyprland 1-1' 'gl-user 1-1' 'gl-front 1-1' 'gl-sql 1-1' 'grassfield-desktop 1-1' 'chromium 1-1' 'kio-extras 1-1' ;;
  -Qqd) echo gl-dep ;;
  -Qq) printf '%s\n' grassfield-desktop gl-app ;;
  -Qi) printf '%s\n' 'Name            : grassfield-desktop' 'Optional Deps   : kio-extras: network places' 'Required By     : None'
       [[ \$# != 1 ]] || printf '%s\n' '' 'Name            : gl-old' 'Provides        : gl-tool=1' 'Conflicts With  : None' '' 'Name            : gl-app' 'Provides        : None' \
         '' 'Name            : gl-user' 'Provides        : None' '' 'Name            : gl-sql' 'Provides        : None' 'Conflicts With  : gl-none  sql>=11' ;;
  -Slq) printf '%s\n' gl-app gl-dep gl-old gl-new gl-held gl-up gl-swap gl-beside gl-maria gl-else hyprland glibc ;;
  -Si) while [[ \${1-} != -- ]]; do shift; done; shift
       for n in "\$@"; do c=None; [[ \$n == gl-swap ]] && c='gl-old>=1'; [[ \$n == gl-beside ]] && c='gl-old gl-user'
         [[ \$n == gl-swap && -e $work/new-conflict && -e $work/cache/gl-swap-1-1-any.pkg.tar.zst ]] && c='gl-old gl-user'
         [[ \$n == gl-new && -e $work/new-conflict && -e $work/cache/gl-new-1-1-any.pkg.tar.zst ]] && c='gl-app'
         p=None; [[ \$n == gl-maria ]] && p='sql=12  libsql.so=3-64'; [[ \$n == gl-else ]] && p='gl-tool=2'
         printf '%s\n' "Name            : \$n" "Provides        : \$p" "Conflicts With  : \$c" 'Replaces        : None'; done ;;
  -R | -Rs) if [[ \$2 == --print ]]; then
         [[ -e $work/front && \$* == *' -- gl-old' && \$* != *'--assume-installed gl-tool='* ]] &&
           { echo ":: removing gl-old breaks dependency 'gl-tool' required by gl-front"; exit 1; }
         for n in \$(names "\$@"); do echo "\$n"; [[ \$n == gl-dep ]] && echo hyprland; done; exit 0
       fi; [[ -e $work/broken ]] && { echo 'error: failed to commit transaction (x)'; exit 1; }; exit 0 ;;
  -S) if [[ \$* == *--print* ]]; then
        for n in \$(names "\$@"); do
          [[ -e $work/renewed ]] && { echo "\$n 9-1 file:///r/\$n-9-1-any.pkg.tar.zst"; continue; }
          case \$n in gl-up) echo 'gl-up 1-1 file:///r/gl-up-1-1-any.pkg.tar.zst'; echo 'gl-app 2-1 file:///r/gl-app-2-1-any.pkg.tar.zst' ;;
            gl-app | gl-dep) [[ \$* == *--needed* ]] || echo "\$n 1-1 file:///r/\$n-1-1-any.pkg.tar.zst" ;;
            gl-old) [[ \$* == *--needed* ]] || echo "\$n 3-1 file:///r/\$n-3-1-any.pkg.tar.zst" ;;
            *) echo "\$n 1-1 file:///r/\$n-1-1-any.pkg.tar.zst" ;; esac
        done; exit 0
      fi
      [[ -e $work/slow-change ]] && for _ in {1..15}; do sleep 0.1; done; exit 0 ;;
  -Sw) trap 'echo interrupted; exit 130' INT; mkdir -p "$work/cache"
       if [[ -e $work/slow ]]; then for _ in {1..300}; do sleep 0.1; done; fi
       for n in \$(names "\$@"); do echo 0123456789 >"$work/cache/\$n-1-1-any.pkg.tar.zst"; done
       [[ ! -e $work/renew ]] || touch "$work/renewed" ;; # the lists change while it downloads
  -D | -Dk | -Sc) exit 0 ;;
  -Scc) read -r a; read -r b; echo "answers \$a \$b" >>"$calls" ;;
  *) exit 1 ;;
esac
EOF
cat >"$stub/pacman-conf" <<EOF
#!/bin/bash
case "\$1" in DBPath) cat "$work/dbpath" ;; HoldPkg) printf 'pacman\nglibc\n' ;; CacheDir) echo $work/cache/ ;; esac
EOF
echo "$db/" >"$work/dbpath"
printf '#!/bin/bash\nexit 0\n' >"$stub/logger"
printf '#!/bin/bash\necho "systemd-inhibit $*" >>%q\nexit 0\n' "$calls" >"$stub/systemd-inhibit"
cat >"$stub/systemd-run" <<STUB
#!/bin/bash
echo "systemd-run \$*" >>"$calls"
[[ -e $work/unit-busy ]] && exit 1
while ((\$#)) && [[ \$1 != -- ]]; do shift; done
shift
echo '0::/system.slice/grassland-helper.service' >"$work/cgroup"
/usr/bin/env -i /usr/bin/bash -p "\$@"
rc=\$?
rm -f "$work/cgroup"
exit \$rc
STUB
chmod +x "$stub"/*

copy=$work/helper
sed -e "s#/run/grassfield-store#$run#g" \
    -e "s#/usr/share/omarchy/install/#$lists/#g" \
    -e "s#/usr/lib/grassfield/grassland-helper#$copy#g" \
    -e "s#/var/lib/pacman#$db#g" \
    -e "s#^export PATH=/usr/bin LC_ALL=C#export PATH=$stub:/usr/bin LC_ALL=C#" \
    -e 's#^((EUID == 0)) || {.*#true#' \
    -e 's#== 0:755#== $(id -u):755#; s#== 0:600#== $(id -u):600#' \
    -e "s#^GL_SYSTEMD=/run/systemd/system#GL_SYSTEMD=$work/systemd#" \
    -e "s#^GL_CGROUP=/proc/self/cgroup#GL_CGROUP=$work/cgroup#" \
    "$helper" >"$copy"
for want in "$run" "$lists/omarchy-base.packages" "$copy" "$db/db.lck" "$stub:/usr/bin" '$(id -u):755' '$(id -u):600' "GL_SYSTEMD=$work/systemd" "GL_CGROUP=$work/cgroup"; do
  grep -qF -- "$want" "$copy" || bad "the copy lacks its replacement: $want"
done
grep -q 'EUID == 0' "$copy" && bad "the root check is still there"
chmod +x "$copy"
((fails == 0)) || { echo "stopped: the copy is not what the test expects"; exit 1; }

n=0
go() { # verb names -> rc, log
  n=$((n + 1))
  id=$(printf '%032x' "$n")
  : >"$calls"
  "$copy" "$1" "$id" "${@:2}" </dev/null >/dev/null 2>&1
  rc=$?
  log=$(cat "$run/$id.log" 2>/dev/null)
}
is() { # code what verb names
  local want=$1 what=$2
  shift 2
  go "$@"
  [[ $rc == "$want" && ($want == 2 || $(cat "$run/$id.exit" 2>/dev/null) == "$want") ]] && ok "$what: $want" || bad "$what: $rc, expected $want ($log)"
}
ran() { grep -qxF -- "$1" "$calls"; }
quiet_calls() { ! grep -qE '^pacman (-S |-Sw|-Rs --noconfirm|-D|-Sc)' "$calls" || [[ $(grep -E '^pacman (-S |-Sw|-Rs --noconfirm|-D|-Sc)' "$calls" | grep -cv -- --print) == 0 ]]; }

# Arguments: exact names, known verbs, one use of an operation id.
is 2 "no such verb" upgrade gl-app
is 2 "no name" install
is 2 "an option for a name" install --config
is 2 "a path for a name" install ./gl.pkg.tar.zst
is 2 "a pattern for a name" remove 'gl-*'
is 2 "names given to clean" clean gl-app
is 2 "swap wants two" swap gl-old
is 2 "the unit's form outside the unit" unit install gl-new
"$copy" install XYZ gl-new >/dev/null 2>&1; [[ $? == 2 ]] && ok "a malformed operation id: 2" || bad "a malformed operation id"
go install gl-new; first=$id
"$copy" install "$first" gl-new >/dev/null 2>&1; [[ $? == 2 ]] && ok "an operation id used before: 2" || bad "an operation id used twice"

is 0 "install" install gl-new
expect "… downloads first" ran "pacman -Sw --noconfirm --noprogressbar -- gl-new"
expect "… then installs that name" ran "pacman -S --needed --noconfirm --noprogressbar -- gl-new"
[[ -e $run/$id.changing && -s $run/$id.received && -s $run/$id.started ]] && ok "… and says how far it is" || bad "… its files are missing"
is 0 "install of a dependency that is there" install gl-dep
expect "… makes it the person's own" ran "pacman -D --asexplicit -- gl-dep"
is 0 "download" download gl-new
grep -q '^pacman -S --needed --noconfirm' "$calls" && bad "download installed something" || ok "… installs nothing"
is 5 "a name no repository has" install gl-nowhere
is 5 "a plan that would change an installed package" install gl-up
expect "… and nothing ran" quiet_calls
is 5 "a package held back by IgnorePkg" install gl-held
is 0 "reinstall at the same version" reinstall gl-app
expect "… installs it again" ran "pacman -S --noconfirm --noprogressbar -- gl-app"
is 5 "reinstall when the repositories have another version" reinstall gl-old
is 5 "reinstall of what is not installed" reinstall gl-new
is 0 "remove" remove gl-app
expect "… keeps changed configuration (-Rs, not -Rns) and never cascades" ran "pacman -Rs --noconfirm --noprogressbar -- gl-app"
is 6 "remove a package of the system" remove hyprland
is 6 "remove a package of Omarchy's lists" remove gl-app chromium
is 6 "remove what Grassfield uses as an option" remove kio-extras
is 6 "a removal that takes one of the system's along" remove gl-dep
expect "… and nothing ran" quiet_calls
is 5 "remove what is not installed" remove gl-new
is 0 "mark-dependency" mark-dependency gl-app
expect "… says so to pacman" ran "pacman -D --asdeps -- gl-app"
is 6 "mark-dependency of a package of the system" mark-dependency hyprland
is 0 "swap with a conflict" swap gl-old gl-swap
expect "… answers that conflict alone" ran "pacman -S --needed --noconfirm --ask=4 --noprogressbar -- gl-swap"
expect "… and takes the old one away when it was no conflict for pacman" ran "pacman -Rs --noconfirm --noprogressbar -- gl-old"
is 5 "swap that would also remove another package" swap gl-old gl-beside
expect "… and nothing ran" quiet_calls
is 5 "swap when only an installed package declares the conflict, with a name the new one provides" swap gl-old gl-maria
expect "… says which" grep -qF "beside gl-sql" <<<"$log"
expect "… and nothing ran" quiet_calls
is 6 "swap of a package of the system" swap hyprland gl-new
is 0 "swap without a conflict" swap gl-app gl-new
expect "… removes the former after" ran "pacman -Rs --noconfirm --noprogressbar -- gl-app"
is 6 "swap whose removal would take one of the system's along" swap gl-dep gl-new
expect "… is known before anything changes" quiet_calls
touch "$work/front"
is 5 "swap of a package that another needs" swap gl-old gl-new
expect "… is known before anything changes" quiet_calls
go swap gl-old gl-else
expect "swap counts what the new one provides in its place" ran "pacman -S --needed --noconfirm --noprogressbar -- gl-else"
rm "$work/front"
is 0 "clean" clean
expect "… keeps what is installed" ran "pacman -Sc --noconfirm"
is 0 "clean-all" clean-all
expect "… answers its two questions" ran "answers y y"

# What was read and downloaded is installed, or nothing.
touch "$work/renew"
for what in "install gl-new" "swap gl-app gl-new"; do
  rm -f "$work/renewed"
  # shellcheck disable=SC2086
  is 5 "the lists were renewed during the download: $what" $what
  expect "… says so" grep -qF "the plan changed during the download" <<<"$log"
  [[ ! -e $run/$id.changing ]] && ! grep -qE '^pacman (-S |-Rs )' <(grep -v -- --print "$calls") && ok "… and nothing was installed" || bad "… and something was"
done
rm -f "$work/renewed"
is 5 "the lists were renewed during the download: reinstall" reinstall gl-app
[[ ! -e $run/$id.changing ]] && ok "… and nothing was installed" || bad "… and something was"
rm -f "$work/renew" "$work/renewed"
# The same versions, but the lists say another conflict once they are downloaded: with a third package, or with the old one after all.
touch "$work/new-conflict"
for what in "swap gl-old gl-swap" "swap gl-app gl-new"; do
  rm -f "$work/cache"/*
  # shellcheck disable=SC2086
  is 5 "another conflict after the download: $what" $what
  expect "… says so" grep -qF "conflicts with changed during the download" <<<"$log"
  [[ ! -e $run/$id.changing ]] && ! grep -qE '^pacman (-S |-Rs )' <(grep -v -- --print "$calls") && ok "… and nothing was installed" || bad "… and something was"
done
rm -f "$work/new-conflict"

# Before anything: a system that is ready.
touch "$work/unfinished"
is 4 "an update that did not finish: install" install gl-new
is 4 "an update that did not finish: remove" remove gl-app
rm "$work/unfinished"
touch "$db/db.lck"
is 3 "pacman's lock: install" install gl-new
is 3 "pacman's lock: remove" remove gl-app
(exec 5>>"$db/db.lck"; sleep 6) &
holder=$!
is 3 "unlock while a process holds the lock" unlock
[[ -e $db/db.lck ]] && ok "… leaves it" || bad "… removed a lock that was held"
kill "$holder" 2>/dev/null; wait "$holder" 2>/dev/null
pkill -P "$holder" 2>/dev/null
for _ in {1..70}; do held=0; for fd in /proc/[0-9]*/fd/*; do [[ $fd -ef $db/db.lck ]] && held=1; done; ((held)) || break; sleep 0.1; done
echo "/elsewhere" >"$work/dbpath"
is 1 "unlock with another database folder" unlock
echo "$db/" >"$work/dbpath"
is 0 "unlock of a lock nothing holds" unlock
[[ ! -e $db/db.lck ]] && ok "… removes it" || bad "… the lock is still there"
expect "… and has the database read" ran "pacman -Dk"
is 0 "unlock without a lock" unlock

# Its lock is the Store's too: held, the run says busy.
(flock 9; sleep 3) 9<"$run/helper.lock" &
sleep 0.3
is 3 "the Store's helper runs" install gl-new
wait

# A failure of pacman's is one.
touch "$work/broken"; is 1 "pacman fails" remove gl-app; rm "$work/broken"

# A stop: at once while it downloads, at the end once packages change.
stop_when() { # file verb names: SIGINT to the program once <op>.<file> is there
  local file=$1
  shift
  n=$((n + 1))
  id=$(printf '%032x' "$n")
  : >"$calls"
  # A background program of a script has its interrupt ignored; env gives it back, as a terminal has it.
  env --default-signal=INT,TERM "$copy" "$1" "$id" "${@:2}" </dev/null >/dev/null 2>&1 &
  local p=$!
  for _ in {1..80}; do [[ -e $run/$id.$file ]] && break; sleep 0.05; done
  sleep 0.3
  kill -INT "$p"
  wait "$p"
  rc=$?
  log=$(cat "$run/$id.log")
}
touch "$work/slow"
stop_when started install gl-new
[[ $rc == 130 && ! -e $run/$id.changing && $(cat "$run/$id.exit") == 130 ]] && ok "Ctrl+C while it downloads: 130, nothing changed" || bad "Ctrl+C while it downloads: $rc ($log)"
rm "$work/slow"
touch "$work/slow-change"
stop_when changing install gl-new
[[ $rc == 0 && $log == *'going on to the end'* ]] && ok "Ctrl+C while packages change: it goes on to its end" || bad "Ctrl+C while packages change: $rc ($log)"
rm "$work/slow-change"

# Under systemd it runs as a unit of its own name; a name that is taken is "busy".
mkdir "$work/systemd"
is 0 "in its unit" install gl-new
grep -q '^systemd-run --unit=grassland-helper .*-p KillMode=mixed -p TimeoutStopSec=30min -- ' "$calls" && ok "… started by systemd-run, stopped gently" || bad "… $(grep systemd-run "$calls")"
touch "$work/slow"
stop_when started install gl-new
[[ $rc == 130 ]] && ok "Ctrl+C asks the unit to stop: 130" || bad "Ctrl+C with the unit: $rc ($log)"
rm "$work/slow"
touch "$work/unit-busy"; is 3 "the unit's name is taken" install gl-new; rm "$work/unit-busy"

# The files of 16 operations are kept.
kept=$(find "$run" -name '*.started' | wc -l)
((kept <= 17)) && ok "old operations are forgotten ($kept kept)" || bad "$kept operations kept"

((fails == 0)) || { echo "$fails failure(s)"; exit 1; }
