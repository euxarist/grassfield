#!/usr/bin/env bash
# ADR-0105 (R12): packaging/pacman/grassfield-snapshot-helper, the root program of System Snapshots…, on a copy whose paths point at
# a temporary tree, with stand-ins for snapper, bootctl and systemctl that record their arguments: its closed command line, its empty
# environment, what starts the computer, the entries it accepts and the ones it does not, a restore that waits, a snapshot made and
# its start-up entry waited for; then its polkit policy and its place in the package. Nothing here needs root or touches the system.
set -uo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/snapshot-helper.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fails=0
pass() { echo "  ok   $1"; }
fail() { echo "  FAIL $1"; fails=$((fails + 1)); }
expect() { [[ $2 == "$3" ]] && pass "$1" || fail "$1: got '$2', want '$3'"; }

src=$root/packaging/pacman/grassfield-snapshot-helper
mkdir -p "$tmp/bin" "$tmp/store/restore" "$tmp/esp/EFI/Linux" "$tmp/esp/loader/entries" "$tmp/snapshots"/{9,11,12}/snapshot "$tmp/plugins"
touch "$tmp/root-config"
cat >"$tmp/bin/snapper" <<SH
#!/bin/bash
printf 'snapper %s\n' "\$*" >>"$tmp/calls"
env >"$tmp/env"
[[ -e $tmp/snapper-fails ]] && exit 1
case "\$*" in
  *" list "*) cat "$tmp/list.json" ;;
  *" create "*) mkdir -p "$tmp/snapshots/13/snapshot"; echo 13 ;;
esac
SH
cat >"$tmp/bin/bootctl" <<SH
#!/bin/bash
[[ \$1 == --print-boot-path ]] && { [[ -e $tmp/no-esp ]] && exit 1; echo "$tmp/esp"; exit; }
printf 'bootctl %s\n' "\$*" >>"$tmp/calls"
[[ \$1 == set-oneshot ]] || exit 0
if [[ -n \$2 ]]; then { printf '\007\000\000\000'; printf '%s\000' "\$2" | sed 's/./&\x00/g'; } >"$tmp/oneshot"; else rm -f "$tmp/oneshot"; fi
SH
cat >"$tmp/bin/systemctl" <<SH
#!/bin/bash
[[ -e $tmp/builds ]] || { echo inactive; exit 3; }
rm "$tmp/builds"
printf 'snapshot-13\tomarchy-ab-linux-1.efi@snapshot-13\tnew\n' >>"$tmp/store/entries"
echo activating
SH
chmod +x "$tmp/bin/"*
printf '{\n "root": [ {"number": 0, "date": "", "description": "current"}, {"number": 12, "date": "2026-12-26 20:02:06", "description": "4.5.0"} ]\n}\n' >"$tmp/list.json"
sed -e "s#/usr/bin/snapper#$tmp/bin/snapper#g" -e "s#/usr/bin/bootctl#$tmp/bin/bootctl#g" -e "s#/usr/bin/systemctl#$tmp/bin/systemctl#g" \
  -e "s#^GS_STORE=.*#GS_STORE=$tmp/store#" -e "s#^GS_CONFIG=.*#GS_CONFIG=$tmp/root-config#" -e "s#^GS_SNAPSHOTS=.*#GS_SNAPSHOTS=$tmp/snapshots#" \
  -e "s#^GS_PACMAN_LOCK=.*#GS_PACMAN_LOCK=$tmp/db.lck#" -e "s#^GS_SOFTWARE_LOCK=.*#GS_SOFTWARE_LOCK=$tmp/helper.lock#" \
  -e "s#^GS_ONESHOT=.*#GS_ONESHOT=$tmp/oneshot#" -e "s#^GS_PLUGIN=.*#GS_PLUGIN=$tmp/plugins/20-omarchy-boot#" -e "s#^GS_LIMINE=.*#GS_LIMINE=$tmp/bin/limine-entry-tool#" \
  -e "s#/usr/lib/grassfield/grassfield-snapshot-helper#$tmp/helper#" "$src" >"$tmp/helper"
chmod +x "$tmp/helper"

helper() { # args...: rc, out
  : >"$tmp/calls"
  out=$("$tmp/helper" "$@" 2>"$tmp/err")
  rc=$?
}
calls() { tr '\n' '|' <"$tmp/calls"; }
field() { python3 -I -c 'import json,sys; print(json.dumps(json.loads(sys.argv[1]).get(sys.argv[2]), separators=(",", ":")))' "$out" "$1"; }

echo "== the command line is closed"
for args in "" "restore 12" "delete 12" "list all" "create x" "boot" "boot 0" "boot 012" "boot -1" "boot 12x" "boot 1234567890" "boot 12 13" "cancel 12" "cancel x" "--help"; do
  # shellcheck disable=SC2086
  helper $args
  expect "refuses '$args' (exit 2, nothing run)" "$rc:$out:$(calls)" "2::"
done
for arg in '12;id' '$(id)' $'12\n13' '1 2' '../12'; do
  helper boot "$arg"
  expect "refuses boot '${arg//$'\n'/ }'" "$rc:$out:$(calls)" "2::"
done

echo "== no variable reaches snapper"
printf 'touch %s\n' "$tmp/pwned" >"$tmp/evil"
snapper_was() { :; }
export -f snapper_was
FOO=1 BASH_ENV=$tmp/evil ENV=$tmp/evil SNAPPER=1 helper list
expect "list works" "$rc" 0
expect "only what the helper and bash set themselves" "$(cut -d= -f1 "$tmp/env" | LC_ALL=C sort | paste -sd' ')" "LC_ALL PWD SHLVL _"
[[ -e $tmp/pwned ]] && fail "BASH_ENV was read" || pass "BASH_ENV was not read"
unset -f snapper_was

echo "== what starts the computer"
helper list
expect "nothing known: none" "$(field starter)" '"none"'
expect "the list is snapper's own" "$(field snapshots)" '{"root":[{"number":0,"date":"","description":"current"},{"number":12,"date":"2026-12-26 20:02:06","description":"4.5.0"}]}'
expect "asked in UTC, of the root configuration" "$(calls)" "snapper --utc --iso --jsonout -c root list --columns number,date,description|"
printf '#!/bin/sh\n' >"$tmp/bin/limine-entry-tool" && chmod +x "$tmp/bin/limine-entry-tool"
helper list; expect "Limine's tool: limine" "$(field starter)" '"limine"'
echo "phase=trial" >"$tmp/store/state"; helper list; expect "a switch on trial: still limine" "$(field starter)" '"limine"'
rm "$tmp/store/state"; touch "$tmp/plugins/20-omarchy-boot"; helper list; expect "Omarchy's snapper plugin: systemd-boot" "$(field starter)" '"systemd-boot"'
rm "$tmp/plugins/20-omarchy-boot"; helper boot 12; expect "with Limine no start is prepared" "$rc:$(field reason):$(calls)" '1:"starter":'
printf 'phase=trial\nphase=active\n' >"$tmp/store/state"; helper list; expect "the switch is done: systemd-boot" "$(field starter)" '"systemd-boot"'

echo "== the start-up entries"
printf 'omarchy\tomarchy-ab-linux-1.efi\tOmarchy\nsnapshot-12\tomarchy-ab-linux-1.efi@snapshot-12\tS\nsnapshot-9\tomarchy-ab-9.conf\tS\nsnapshot-11\tomarchy-ab-linux-2.efi@snapshot-11\tno image\nsnapshot-7\tomarchy-ab-linux-1.efi@snapshot-7\tgone\n' >"$tmp/store/entries"
echo k >"$tmp/esp/EFI/Linux/omarchy-ab-linux-1.efi"; echo k >"$tmp/esp/loader/entries/omarchy-ab-9.conf"; : >"$tmp/esp/EFI/Linux/omarchy-ab-linux-2.efi"
helper list; expect "a published entry of a snapshot that is there" "$(field startable)" "[12,9]"
helper boot 12; expect "boot 12" "$rc:$out:$(calls)" '0:{"ok":true,"armed":12}:bootctl set-oneshot omarchy-ab-linux-1.efi@snapshot-12|'
helper boot 9; expect "boot 9, a signed entry" "$rc:$(calls)" "0:bootctl set-oneshot omarchy-ab-9.conf|"
for n in 11 7 5; do helper boot $n; expect "boot $n: no image, no snapshot, no entry" "$rc:$(field reason):$(calls)" '1:"entry":'; done
cp "$tmp/store/entries" "$tmp/good"
for bad in '../../x.efi@snapshot-12' '--help' '@current' '/etc/passwd' 'a b.efi' 'omarchy-ab-linux-1.efi@snapshot-12@x' 'omarchy-ab-9.conf@x' 'omarchy-ab-linux-1' ''; do
  printf 'snapshot-12\t%s\tS\n' "$bad" >"$tmp/store/entries"
  helper boot 12; expect "the entry '$bad' is not one" "$rc:$(field reason):$(calls)" '1:"entry":'
done
cp "$tmp/good" "$tmp/store/entries"
chmod 666 "$tmp/store/entries"; helper boot 12; expect "a list anyone can write is not read" "$rc:$(calls)" "1:"
chmod 644 "$tmp/store/entries"; mv "$tmp/store/entries" "$tmp/moved"; ln -s "$tmp/moved" "$tmp/store/entries"
helper boot 12; expect "nor a link" "$rc:$(calls)" "1:"
rm "$tmp/store/entries"; mv "$tmp/moved" "$tmp/store/entries"
touch "$tmp/no-esp"; helper boot 12; expect "no start-up partition: nothing" "$rc:$(field reason):$(calls)" '1:"entry":'; rm "$tmp/no-esp"
for state in pending swapping swapped; do
  printf 'STATE=%s\n' $state >"$tmp/store/restore/journal"; helper boot 12
  expect "a restore that is $state keeps the next start" "$rc:$(field reason):$(calls)" '1:"restore":'
done
echo "STATE=done" >"$tmp/store/restore/journal"; helper boot 12; expect "a restore that ended does not" "$rc" 0

echo "== the next start"
helper list; expect "what it uses is in the list" "$rc:$(field armed)" "0:12"
helper cancel; expect "cancel: the current system again" "$rc:$out:$(calls)" '0:{"ok":true,"armed":0}:bootctl set-oneshot |'
helper list; expect "the list says so" "$(field armed)" 0
helper cancel; expect "nothing to cancel: nothing is run" "$rc:$out:$(calls)" '0:{"ok":true,"armed":0}:'
"$tmp/bin/bootctl" set-oneshot omarchy-ab-linux-1.efi
helper list; expect "another entry is not a snapshot" "$(field armed)" 0
helper cancel; expect "and is left as it is" "$rc:$(calls)" "0:"
helper boot 12
echo "STATE=pending" >"$tmp/store/restore/journal"; helper cancel
expect "a restore that waits is not cancelled" "$rc:$(field reason):$(calls)" '1:"restore":'
echo "STATE=done" >"$tmp/store/restore/journal"; helper cancel

echo "== create"
touch "$tmp/builds"
helper create
expect "one snapshot of root, then snapper's own clean-up, then the list" "$(calls)" \
  "snapper -c root create -c number -d Grassfield Settings -p|snapper -c root cleanup number|snapper --utc --iso --jsonout -c root list --columns number,date,description|"
expect "its number" "$rc:$(field made)" "0:13"
expect "its entry was waited for" "$(field startable)" "[13,12,9]"
touch "$tmp/db.lck"; helper create; expect "pacman runs: no snapshot of packages half replaced" "$rc:$(field reason):$(calls)" '1:"software":'
helper list; expect "the list is there all the same" "$rc" 0; rm "$tmp/db.lck"
exec 8>"$tmp/helper.lock"; flock 8; helper create; expect "one of Grassfield's programs installs: none either" "$rc:$(field reason):$(calls)" '1:"software":'
exec 8>&-; helper create; expect "it is over: a snapshot" "$rc:$(field made)" "0:13"
touch "$tmp/snapper-fails"; helper create; expect "snapper failed: said, nothing after it" "$rc:$(field reason):$(calls)" '1:"snapper":snapper -c root create -c number -d Grassfield Settings -p|'
helper list; expect "list too" "$rc:$(field reason)" '1:"snapper"'; rm "$tmp/snapper-fails"
echo "garbage" >"$tmp/list.json"; helper list; expect "an answer that is no list" "$rc:$(field reason)" '1:"snapper"'
rm "$tmp/root-config"; helper create; expect "no root configuration: nothing is run" "$rc:$(field reason):$(calls)" '1:"config":'

echo "== what it is not"
grep -vE '^\s*#' "$src" >"$tmp/code"
for word in 'snapper .*(delete|rollback|undochange|modify|set-config)' 'omarchy-(snapshot|boot-sync (sync|restore|pin)|boot-partitions|boot-backend)' '\beval\b' '\bsource\b' 'rm ' '\bsudo\b'; do
  if grep -nE "$word" "$tmp/code" >/dev/null; then fail "the program holds: $word"; else pass "no $word"; fi
done
python3 -I - "$root/packaging/pacman/org.grassfield.snapshots.policy" <<'PY' && pass "polkit: one action for each verb of this program, an administrator's password, never inactive or remote; a start asks each time" || fail "polkit policy"
import sys, xml.etree.ElementTree as ET
a = ET.parse(sys.argv[1]).getroot().findall("action")
want = {"list": ("list", "auth_admin_keep"), "create": ("create", "auth_admin_keep"), "start": ("boot", "auth_admin"), "cancel": ("cancel", "auth_admin_keep")}
assert [x.get("id") for x in a] == ["org.grassfield.snapshots." + i for i in want]
key = "org.freedesktop.policykit."
for x, (verb, asks) in zip(a, want.values()):
    d = x.find("defaults")
    assert (d.find("allow_any").text, d.find("allow_inactive").text, d.find("allow_active").text) == ("no", "no", asks)
    notes = {n.get("key"): n.text for n in x.findall("annotate")}
    # Without argv1 pkexec would take the action for every verb.
    assert notes.pop(key + "exec.path") == "/usr/lib/grassfield/grassfield-snapshot-helper" and notes.pop(key + "exec.argv1") == verb
    assert notes == ({key + "imply": "org.grassfield.snapshots.create org.grassfield.snapshots.cancel"} if verb == "list" else {})
    assert len(x.findall("message")) == 2 and len(x.findall("description")) == 2
assert len({m.text for x in a for m in x.findall("message")}) == 8
PY
grep -q 'packaging/pacman/grassfield-snapshot-helper"' "$root/packaging/arch/PKGBUILD" && grep -q 'polkit-1/actions/org.grassfield.snapshots.policy' "$root/packaging/arch/PKGBUILD" &&
  pass "both are in the package" || fail "not in packaging/arch/PKGBUILD"

((fails == 0)) && echo "snapshot-helper: PASS" || { echo "snapshot-helper: $fails FAIL"; exit 1; }
