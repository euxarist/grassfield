#!/usr/bin/env bash
# grassfield-backup against the real restic, on a scratch home (ADR-0104; docs/specs/backup.md, "Tests"): set-up and the recovery
# sheet, a backup and its copies, the failures (disk gone, another repository in its place, wrong key, a full disk, an interruption), a file's
# versions, a version put back beside or in place, a full restore in a new folder and in place, on another computer with the sheet.
# No real home, Vault, unit or notification is touched: a development process with its own HOME and a test Vault (ADR-0019). SKIP
# without restic. Its two halves run side by side (about 45 s: every restic command
# spends a third of a second on the key alone).
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root" || exit 1
restic=$(command -v restic) || { echo "SKIP backup: restic is not installed"; exit 0; }
command -v jq >/dev/null || { echo "SKIP backup: jq is not installed"; exit 0; }
[[ -n ${GRASSFIELD_BACKUP_BIN:-} ]] || apps/backup/build-direct.sh >/dev/null || { echo "FAIL backup: build"; exit 1; }
bin=${GRASSFIELD_BACKUP_BIN:-$root/.dev/build/grassfield-backup}

t=$(mktemp -d)
trap 'chmod -R u+rwx "$top" 2>/dev/null; rm -rf "$top"' EXIT
top=$t
pids=()
# shellcheck source=tests/integration/backup-lib.sh
. tests/integration/backup-lib.sh

make_home() {
  mkdir -p "$home/Documents/Sub" "$home/.cache/big" "$home/.local/share/Trash/files" "$home/Videos" "$home/.local/share/keyrings" "$t/usb" "$t/usb2"
  odd=$'we[ir]d*  \\x $HOME é\nline.txt'
  echo one >"$home/Documents/report.txt"
  echo odd >"$home/Documents/$odd"
  echo ro >"$home/Documents/Sub/read-only"
  chmod 400 "$home/Documents/Sub/read-only"
  chmod 500 "$home/Documents/Sub"
  ln -s report.txt "$home/Documents/link"
  echo junk >"$home/.cache/big/x"
  echo junk >"$home/.local/share/Trash/files/x"
  echo film >"$home/Videos/film"
  echo vault >"$home/.local/share/keyrings/login.keyring"
  touch -d '2026-01-02 03:04:05.678901234' "$home/Documents/report.txt"
}
snaps() { RESTIC_PASSWORD=$key "$restic" -r "$1/Grassfield Backups" snapshots --json --no-lock 2>/dev/null; }

part_one() {
  computer one
  make_home
  echo "set-up"
  is "nothing set up: a run does nothing" "$(gb run --scheduled; echo $?)" 0
  a=$(gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/usb\",\"name\":\"USB\"}")
  is "a folder is set up" "$(jq -r .ok <<<"$a")" true
  id=$(jq -r .id <<<"$a")
  key=$(key "$id")
  ok "the key has 30 characters in six groups" grep -qE '^([0-9A-HJKMNP-TV-Z]{5}-){5}[0-9A-HJKMNP-TV-Z]{5}$' <<<"$key"
  ok "the key is not in backup.json" bash -c "! grep -qF '$key' '$home/.local/state/grassfield/backup.json'"
  is "backup.json is private" "$(mode "$home/.local/state/grassfield/backup.json")" 600
  is "the same place twice is refused" "$(gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/usb\"}" | jq -r .reason)" already
  mkdir -p "$t/busy/Grassfield Backups" && touch "$t/busy/Grassfield Backups/mine"
  is "a folder of that name with other files is refused" "$(gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/busy\"}" | jq -r .reason)" occupied
  is "no backup before the recovery sheet" "$(gb run --scheduled; json '.destinations[0].lastResult')" sheet
  is "the sheet is saved" "$(gb sheet "$t/sheet.txt" | jq -r .ok)" true
  ok "the sheet holds the key" grep -qF "$key" "$t/sheet.txt"
  is "the sheet is private" "$(mode "$t/sheet.txt")" 600

  echo "backup"
  gb set <<<"{\"excludes\":[\"$home/Videos\"]}" >/dev/null
  is "a folder outside the home is not an exclusion" "$(gb set <<<'{"excludes":["/etc"]}' | jq -r .reason)" outside
  is "the first backup works" "$(gb run --scheduled; json '.destinations[0].lastResult')" ok
  content=$(RESTIC_PASSWORD=$key "$restic" -r "$t/usb/Grassfield Backups" ls --no-lock --recursive latest "$home" 2>/dev/null)
  ok "the documents are in it" grep -qF "/Documents/report.txt" <<<"$content"
  for left in .cache/big Trash/files Videos; do ok "$left is left out" bash -c "! grep -qF '$left' <<<\"\$1\"" _ "$content"; done
  sleep 1
  echo "two!" >"$home/Documents/report.txt"
  a=$(gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/usb2\",\"name\":\"Second\"}")
  id2=$(jq -r .id <<<"$a")
  is "a second place takes the same key" "$(jq -r --arg i "$id2" '.[$i] | fromjson | .key' "$c/vault.json")" "$key"
  is "and the same sheet" "$(jq -r .sheet <<<"$a")" true
  gb run --scheduled
  is "the second place receives both backups" "$(snaps "$t/usb2" | jq length)" 2
  is "with their own dates" "$(snaps "$t/usb2" | jq -c 'map(.time)')" "$(snaps "$t/usb" | jq -c 'map(.time)')"
  is "no lock is left" "$(ls "$t/usb/Grassfield Backups/locks" "$t/usb2/Grassfield Backups/locks" | grep -c '^[0-9a-f]')" 0
  ok "whose they are is in their tags" test "$(snaps "$t/usb" | jq -c 'map(.tags | sort) | unique')" = "[[\"grassfield\",\"grassfield-$(json .owner)\"]]"

  echo "conditions"
  last=$(json '.destinations[0].lastSuccess')
  mkdir -p "$c/power/BAT0" && echo 12 >"$c/power/BAT0/capacity" && echo Discharging >"$c/power/BAT0/status"
  gb run --scheduled
  is "a low battery waits" "$(json .waiting) $(json '.destinations[0].lastSuccess')" "battery $last"
  gb now >/dev/null && gb run --scheduled
  ok "Back Up Now does not wait" test "$(json '.destinations[0].lastSuccess')" -gt "$last"
  rm -r "$c/power"
  gb set <<<'{"pauseHours":1}' >/dev/null
  last=$(json '.destinations[0].lastSuccess')
  gb run --scheduled
  is "paused, nothing runs" "$(json '.destinations[0].lastSuccess')" "$last"
  gb set <<<'{"pauseHours":0}' >/dev/null

  echo "failures"
  mv "$t/usb" "$t/unplugged" && mkdir "$t/usb"
  sleep 1; echo "three" >"$home/Documents/report.txt"
  gb run --scheduled
  is "a disk that is not there: the other place gets the backup" "$(json '[.destinations[].lastResult] | join(" ")')" "missing ok"
  is "and nothing is written in its empty place" "$(ls -A "$t/usb" | wc -l)" 0
  rmdir "$t/usb" && mv "$t/unplugged" "$t/usb"
  gb run --scheduled
  is "it is back: it has a backup again" "$(json '.destinations[0].lastResult')" ok
  mv "$t/usb/Grassfield Backups" "$t/kept" && RESTIC_PASSWORD=$key "$restic" -q -r "$t/usb/Grassfield Backups" init
  gb run --scheduled
  is "another repository in its place is not written to" "$(json '.destinations[0].lastResult') $(snaps "$t/usb" | jq length)" "other 0"
  rm -rf "$t/usb/Grassfield Backups" && mv "$t/kept" "$t/usb/Grassfield Backups"
  cp "$c/vault.json" "$c/vault.kept"
  jq --arg i "$id" '.[$i] = "{\"key\":\"WRONG\"}"' "$c/vault.kept" >"$c/vault.json"
  gb run --scheduled 2>/dev/null
  is "a wrong key is told" "$(json '.destinations[0].lastResult')" key
  cp "$c/vault.kept" "$c/vault.json"
  head -c 60M /dev/urandom >"$home/Documents/large"
  before=$(snaps "$t/usb" | jq length)
  # restic writes 4 MiB a second here: the stop comes while it works, however fast the computer.
  printf '#!/bin/sh\nexec %q --limit-upload 4096 "$@"\n' "$restic" >"$t/slow-restic" && chmod +x "$t/slow-restic"
  restic=$t/slow-restic gb run --scheduled &
  for _ in $(seq 500); do grep -qs '"phase":"backup"' "$c/run/grassfield/backup-progress.json" && break; sleep 0.02; done
  kill -TERM "$(jq -r .pid "$c/run/grassfield/backup-progress.json")"
  wait $!
  is "stopped: said so" "$(json '.destinations[0].lastResult')" stopped
  is "stopped: no lock is left" "$(ls "$t/usb/Grassfield Backups/locks" | wc -l)" 0
  ok "and the backups before it are whole" env RESTIC_PASSWORD="$key" "$restic" -q -r "$t/usb/Grassfield Backups" check
  gb run --scheduled
  ok "the next run makes the backup" test "$(snaps "$t/usb" | jq length)" -gt "$before"
  rm "$home/Documents/large"
}

part_two() {
  computer one
  make_home
  # Three different versions of one file in the first place, the last two in the second one as well.
  id=$(gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/usb\",\"name\":\"USB\"}" | jq -r .id)
  key=$(key "$id")
  gb sheet "$t/sheet.txt" >/dev/null
  gb set <<<"{\"excludes\":[\"$home/Videos\"]}" >/dev/null
  gb run --scheduled
  id2=$(gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/usb2\",\"name\":\"Second\"}" | jq -r .id)
  echo "two!" >"$home/Documents/report.txt"
  gb run --scheduled
  echo "three" >"$home/Documents/report.txt"
  gb run --scheduled
  echo "versions"
  v=$(gb versions "$home/Documents/report.txt")
  is "each different version once, newest first" "$(jq -c '[.versions[].size]' <<<"$v")" "[6,5,4]"
  is "the first one is in both places" "$(jq -c '.versions[2].places | map(.destination) | sort' <<<"$v")" "$(jq -nc --arg a "$id" --arg b "$id2" '[$a,$b] | sort')"
  is "its own date is kept" "$(jq -r '.versions[2].modified' <<<"$v")" "$(date -d '2026-01-02 03:04:05.678' +%s%3N)"
  is "a name with every special character" "$(gb versions "$home/Documents/$odd" | jq '.versions | length')" 1
  is "a file outside the home is refused" "$(gb versions /etc/passwd | jq -r .reason)" outside
  old=$(jq -c '.versions[2] | {destination: .places[0].destination, snapshot: .places[0].snapshot, path: .places[0].path, taken: .taken}' <<<"$v")
  f=$(gb fetch "$(jq -r .destination <<<"$old")" "$(jq -r .snapshot <<<"$old")" "$(jq -r .path <<<"$old")" | jq -r .file)
  is "a version is taken out to look at" "$(cat "$f")" one
  is "a folder's content at a date" "$(gb list "$(jq -r .destination <<<"$old")" "$(jq -r .snapshot <<<"$old")" "$home/Documents" | jq '.items | length')" 4
  put() { gb put <<<"$(jq -c --arg t "$2" --arg m "$1" '. + {target: $t, mode: $m}' <<<"$old")"; }
  p=$(put beside "$home/Documents/report.txt" | jq -r .path)
  is "beside: the old version has its own name" "$(cat "$p") $(cat "$home/Documents/report.txt")" "one three"
  p2=$(put beside "$home/Documents/report.txt" | jq -r .path)
  ok "beside again: another name" test "$p" != "$p2" -a -f "$p2"
  r=$(put replace "$home/Documents/report.txt")
  is "replace: the old version is there" "$(cat "$home/Documents/report.txt") $(stat -c %Y "$home/Documents/report.txt")" "one $(date -d '2026-01-02 03:04:05' +%s)"
  is "and the current one is in the Trash" "$(jq -r .trashed <<<"$r") $(cat "$home/.local/share/Trash/files/report.txt")" "true three"
  rm "$home/Documents/report.txt"
  # A new account has no ~/.local/share yet: its Trash is made, the version comes back.
  mv "$home/.local/share" "$c/share"
  echo newer >"$home/Documents/report.txt"
  is "replace without a Trash yet: one is made" "$(put replace "$home/Documents/report.txt" | jq -r .trashed) $(cat "$home/Documents/report.txt") $(cat "$home"/.local/share/Trash/files/report.txt)" "true one newer"
  mv "$home/.local/share" "$c/new-share" && mv "$c/share" "$home/.local/share"
  rm "$home/Documents/report.txt"
  is "replace a deleted file: back at its place" "$(put replace "$home/Documents/report.txt" | jq -r .path)" "$home/Documents/report.txt"
  is "outside the home is refused" "$(put beside /tmp/x | jq -r .reason)" request
  sub=$(gb versions "$home/Documents/Sub" | jq -c --arg t "$home/Documents/Sub" '.versions[0] | {destination: .places[0].destination, snapshot: .places[0].snapshot, path: .places[0].path, taken, target: $t, mode: "beside"}')
  p=$(gb put <<<"$sub" | jq -r .path)
  is "a read-only folder beside, with its rights" "$(mode "$p") $(cat "$p/read-only")" "500 ro"
  is "nothing unfinished is left" "$(find "$home" -name '.grassfield-restore-*' | wc -l)" 0

  echo "restore"
  latest=$(gb snapshots "$id" | jq -r '.snapshots[0].id')
  first=$(gb snapshots "$id" | jq -r '.snapshots[-1].id')
  want "$id" "$first" new '[]' >/dev/null; gb run-restore 2>/dev/null
  new=$(json .lastRestore.folder)
  is "everything, in a new folder" "$(cat "$new/Documents/report.txt") $(cat "$new/Documents/$odd") $(readlink "$new/Documents/link")" "one odd report.txt"
  want "$id" "$first" new '["Documents/Sub"]' >/dev/null; gb run-restore 2>/dev/null
  is "chosen folders only" "$(cd "$(json .lastRestore.folder)" && find . -mindepth 1 | sort | tr '\n' ' ')" "./Documents ./Documents/Sub ./Documents/Sub/read-only "
  is "a path that climbs is refused" "$(want "$id" "$first" new '["../x"]' | jq -r .reason)" request
  # In place: one changed, one deleted, one touched, a file where a folder was, a folder where a file was, a new file, the Vault.
  echo changed >"$home/Documents/report.txt"
  rm "$home/Documents/$odd"
  chmod 700 "$home/Documents/Sub"; rm -rf "$home/Documents/Sub"; echo "a file now" >"$home/Documents/Sub"
  rm "$home/Documents/link"; mkdir "$home/Documents/link"; echo inside >"$home/Documents/link/x"
  echo mine >"$home/Documents/new"
  echo "vault now" >"$home/.local/share/keyrings/login.keyring"
  echo film >"$home/Videos/film"
  want "$id" "$first" place '[]' >/dev/null; gb run-restore 2>/dev/null
  is "in place: it worked" "$(json .lastRestore.reason)" ""
  aside=$(json .lastRestore.folder)
  is "the files are back" "$(cat "$home/Documents/report.txt") $(cat "$home/Documents/$odd") $(cat "$home/Documents/Sub/read-only") $(readlink "$home/Documents/link")" "one odd ro report.txt"
  is "what they replaced is aside, whole" "$(cat "$aside/Documents/report.txt") $(cat "$aside/Documents/Sub") $(cat "$aside/Documents/link/x")" "changed a file now inside"
  is "nothing else is aside" "$(json .lastRestore.replaced)" 3
  is "a new file stays" "$(cat "$home/Documents/new")" mine
  is "the Vault is left alone" "$(cat "$home/.local/share/keyrings/login.keyring")" "vault now"
  is "the destinations are not forgotten" "$(json '.destinations | length')" 2
  want "$id" "$first" place '[]' >/dev/null; gb run-restore 2>/dev/null
  is "again: nothing to replace" "$(json '.lastRestore | "\(.replaced)\(.folder)\(.reason)"')" "0"
  touch "$home/Documents/report.txt"
  want "$id" "$first" place '["Documents"]' >/dev/null; gb run-restore 2>/dev/null
  is "the same contents with another date are not replaced" "$(json .lastRestore.replaced)" 0

  # A restore that fails after it has read half of the files: nothing in the home has changed.
  echo "changed twice" >"$home/Documents/report.txt"
  echo "changed twice" >"$home/Documents/$odd"
  half=$t/half-restic
  {
    printf '#!/bin/bash\n%q "$@" || exit\n' "$restic"
    printf 'case " $* " in *" --dry-run "*) ;; *" restore "*) exit 1 ;; esac\n'
  } >"$half"
  chmod 700 "$half"
  want "$id" "$first" place '["Documents"]' >/dev/null; restic=$half gb run-restore 2>/dev/null
  is "halfway: it says it failed, and names no folder" "$(json '.lastRestore | "\(.reason)\(.folder)"')" failed
  is "halfway: every file is as it was" "$(cat "$home/Documents/report.txt") $(cat "$home/Documents/$odd")" "changed twice changed twice"
  is "halfway: nothing unfinished is left" "$(find "$home" -name '.grassfield-restore-*' | wc -l) $(json '.unfinished | length')" "0 0"

  echo "another computer"
  computer two
  is "without the key" "$(gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/usb\",\"connect\":true}" | jq -r .reason)" needsKey
  is "with a wrong one" "$(gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/usb\",\"key\":\"$(tr '0-9' '1-90' <<<"$key")\"}" | jq -r .reason)" key
  is "with the key typed in lower case and spaces" "$(gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/usb2\",\"key\":\"$(tr 'A-Z-' 'a-z ' <<<"$key")\"}" | jq -r .existing)" true
  a=$(gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/usb\",\"sheet\":\"$t/sheet.txt\"}")
  is "with the sheet" "$(jq -r '"\(.existing) \(.sheet)"' <<<"$a")" "true true"
  is "a place without backups" "$(gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/two\",\"connect\":true}" | jq -r .reason)" none
  echo "here before" >"$home/other"
  want "$(jq -r .id <<<"$a")" "$latest" place '[]' >/dev/null; gb run-restore 2>/dev/null
  is "the whole home is back" "$(cat "$home/Documents/$odd") $(cat "$home/Documents/Sub/read-only") $(cat "$home/other")" "odd ro here before"
  is "a file's versions of the other computer, with its name" "$(gb versions "$home/Documents/report.txt" | jq -c '[.versions | length > 1, (map(.from != "") | all)]')" "[true,true]"
  gb remove "$(jq -r .id <<<"$a")" >/dev/null
  is "a place removed: its backups stay" "$(json '.destinations | length') $(snaps "$t/usb" | jq 'length > 1')" "1 true"

  echo "the backups of another program"
  # As Déjà Dup 50.2 calls restic (seen on 2026-12-26), with a password of the person's own.
  computer three
  mkdir -p "$home/Documents"
  echo theirs >"$home/Documents/letter"
  theirs() { RESTIC_PASSWORD='my own words 1' "$restic" --json --cleanup-cache "--repo=$t/theirs/restic" "$@"; }
  theirs init --repository-version=2 >/dev/null
  theirs backup --host=vm --tag=deja-dup --group-by=host,tags --exclude-caches --exclude-if-present=.deja-dup-ignore "$home" --exclude=/dev '--exclude=/dev/*' "--exclude=!$home" >/dev/null
  echo "today's" >"$home/Documents/letter"
  a=$(gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/theirs/restic\",\"key\":\"my own words 1\"}")
  id=$(jq -r .id <<<"$a")
  is "its password opens them" "$(jq -r .existing <<<"$a")" true
  is "they are listed as another computer's" "$(gb snapshots "$id" | jq -c '[.snapshots[] | [.own, .host]]')" '[[false,"vm"]]'
  v=$(gb versions "$home/Documents/letter")
  is "a file's version comes from them" "$(cat "$(gb fetch "$id" "$(jq -r '.versions[0].places[0].snapshot' <<<"$v")" "$home/Documents/letter" | jq -r .file)")" theirs
  gb run
  want "$id" "$(gb snapshots "$id" | jq -r '.snapshots[-1].id')" new '[]' >/dev/null
  gb run-restore 2>/dev/null
  is "a full restore too" "$(json .lastRestore.reason)$(cat "$(json .lastRestore.folder)/Documents/letter")" theirs
  is "ours are beside them, and nothing was removed" "$(gb snapshots "$id" | jq -c '[.snapshots[].own]') $(theirs snapshots --tag=deja-dup | jq length)" "[true,false] 1"
}

# Each half in a process and a folder of its own.
for part in one two; do
  (trap - EXIT; t=$top/$part && mkdir "$t" && "part_$part" && exit $((fails > 0))) >"$top/$part.out" 2>&1 &
  pids+=($!)
done
rc=0
for pid in "${pids[@]}"; do wait "$pid" || rc=1; done
cat "$top/one.out" "$top/two.out"
echo
if ((rc)); then echo "FAIL backup: $(cat "$top"/*.out | grep -c '^  FAIL') failed"; exit 1; fi
echo "PASS backup"
