#!/usr/bin/env bash
# The tasks and the agenda as the shell shows them (docs/specs/tasks.md, docs/specs/agenda.md), on the real services, with a pretend
# grassfield-agenda: nothing runs without an account; a month is asked for once; the accounts read again, what is shown follows; a meeting that
# goes on; the widgets and their popovers in every size, what one types in them, and the file of the tasks, private and read again.
set -uo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
if ! command -v qs >/dev/null; then echo "SKIP: no quickshell"; exit 0; fi
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
rc=0
check() { if [[ $2 == 0 ]]; then echo "PASS: $1"; else echo "FAIL: $1"; rc=1; fi; }

mkdir -p "$tmp"/{cfg,bin,state,config,cache,day} && mkdir -m 700 "$tmp/run"
for d in "$root"/shell/*/; do [[ $d == */search/ ]] || ln -s "$d" "$tmp/cfg/$(basename "$d")"; done
# Search's panel needs a layer-shell backend (offscreen has none).
mkdir "$tmp/cfg/search"
for f in "$root"/shell/search/*; do [[ $f == */SearchPanel.qml ]] || ln -s "$f" "$tmp/cfg/search/"; done
printf 'import QtQuick\n\nItem {\n    property var controller\n}\n' >"$tmp/cfg/search/SearchPanel.qml"
cp "$root/tests/shell/day_shown.d/harness.qml" "$tmp/cfg/shell.qml"

# The events are today's, around now: one that goes on with an address, one that is over, one all day, one refused.
cat >"$tmp/bin/grassfield-agenda" <<'P'
#!/usr/bin/env bash
echo "$*" >>"$SAID"
[[ $1 == events ]] || exit 0
now=$(date +%s); today=$(date +%F); [[ $3 == "$(date +%Y-%m)-01" ]] || { echo '{"events":[],"read":1,"partial":[]}'; exit 0; }
e() { printf '{"id":"%s","title":"%s","place":"","start":%s000,"end":%s000,"allDay":%s,"firstDay":"%s","lastDay":"%s","calendar":"Home","link":"%s","answer":"%s","cancelled":false}' "$1" "$2" "$3" "$4" "$5" "$today" "$today" "$6" "$7"; }
printf '{"events":[%s,%s,%s,%s],"read":1,"partial":[%s]}\n' "$(e a "$(<"$TITLE")" $((now - 600)) $((now + 3000)) false https://meet.example/a accepted)" "$(e b Over $((now - 1200)) $((now - 900)) false "" none)" \
  "$(e c Holiday $((now - 40000)) $((now + 40000)) true "" none)" "$(e d Refused $((now + 60)) $((now + 120)) false "" declined)" "$([[ -e $TITLE.partial ]] && echo '"x"')"
P
chmod 755 "$tmp/bin/grassfield-agenda"
echo "Stand-up" >"$tmp/title"

run() { # NAME [STATE]: the harness's part of that name, over that state
  env -u WAYLAND_DISPLAY -u DBUS_SESSION_BUS_ADDRESS -u GRASSFIELD_SESSION PART="$1" SAID="$tmp/said" TITLE="$tmp/title" ACCOUNTS="$tmp/${2:-state}/agenda/accounts.json" GRASSFIELD_AGENDA="$tmp/bin/grassfield-agenda" HOME="$tmp" \
    GRASSFIELD_DEV=1 GRASSFIELD_STATE_HOME="$tmp/${2:-state}" GRASSFIELD_CONFIG_HOME="$tmp/config" XDG_RUNTIME_DIR="$tmp/run" XDG_CACHE_HOME="$tmp/cache" \
    QT_QPA_PLATFORM=offscreen QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml" GRASSFIELD_LANG=en timeout 50 qs -p "$tmp/cfg" --no-color >"$tmp/$1.log" 2>&1
  grep -aoE '(PASS|FAIL): .*' "$tmp/$1.log"
  ! grep -aq 'FAIL:' "$tmp/$1.log" && grep -aq 'part done' "$tmp/$1.log"; check "$1: the shell's part ran to its end" $?
  if grep -aE 'TypeError|ReferenceError|Unable to assign|is not a type|is not installed|Cannot assign|Binding loop' "$tmp/$1.log" | head -5 | grep .; then check "$1: no error in QML" 1; else check "$1: no error in QML" 0; fi
}

: >"$tmp/said"
run tasks
[[ ! -s $tmp/said ]]; check "without an account the agenda program never runs" $?
[[ $(stat -c %a "$tmp/state/tasks.json") == 600 ]]; check "the tasks' file is the person's alone" $?
grep -q '"text":"Call Ewa"' "$tmp/state/tasks.json"; check "the file holds what was added" $?
run again
run widgets
run agenda
[[ $(grep -c "^events --from $(date +%Y-%m)-01" "$tmp/said") == 2 ]]; check "this month is asked for once, and once more when the accounts were read again" $?
rm "$tmp/title.partial"
echo "Stand-up" >"$tmp/title"
run day day
[[ $(stat -c %a "$tmp/day/day.json") == 600 ]] && ! grep -q 'Stand-up\|rent' "$tmp/day/day.json"; check "the day's file is the person's alone and says nothing of the day" $?
exit $rc
