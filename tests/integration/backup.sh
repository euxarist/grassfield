#!/usr/bin/env bash
# grassfield-backup against the real restic, on a scratch home (ADR-0104; docs/specs/backup.md, "Tests"): set-up and the recovery
# sheet, a backup and its copies, the failures (disk gone, another repository in its place, wrong key, a full disk, an interruption), a file's
# versions, a version put back beside or in place, a full restore in a new folder and in place, on another computer with the sheet; the keys and
# the sheets of several places, a Vault that lost its keys, what is said of what is not saved.
# No real home, Vault, unit or notification is touched: a development process with its own HOME and a test Vault (ADR-0019). SKIP
# without restic. Its three parts run side by side (about 45 s: every restic command
# spends a third of a second on the key alone).
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root" || exit 1
restic=$(command -v restic) || { echo "SKIP backup: restic is not installed"; exit 0; }
command -v jq >/dev/null || { echo "SKIP backup: jq is not installed"; exit 0; }
[[ -n ${GRASSFIELD_BACKUP_BIN:-} ]] || apps/backup/build-direct.sh >/dev/null || { echo "FAIL backup: build"; exit 1; }
bin=${GRASSFIELD_BACKUP_BIN:-$root/.dev/build/grassfield-backup}

t=$(mktemp -d)
other=$(mktemp -d /dev/shm/grassfield-backup.XXXXXX) # on another disk than the scratch homes
trap 'chmod -R u+rwx "$top" 2>/dev/null; rm -rf "$top" "$other"' EXIT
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
  is "no backup before the recovery sheet" "$(gb run --scheduled; json '.destinations[0].lastResult')" nosheet
  is "the sheet is saved" "$(gb sheet "$t/sheet.txt" | jq -r .ok)" true
  ok "the sheet holds the key" grep -qF "$key" "$t/sheet.txt"
  is "the sheet is private" "$(mode "$t/sheet.txt")" 600
  is "and nothing waits for it any more" "$(json '"\(.waiting)\(.destinations[0].lastResult)"')" null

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
  # A run that does not end (stability audit 2026-12-30, ST-B09): the program stops it at its time limit, here 1.5 s into a backup of 15 s.
  before=$(snaps "$t/usb" | jq length)
  said=$(restic=$t/slow-restic limit=1500 gb run --scheduled 2>&1; echo "code $?")
  is "past its time limit: the run ends as a failure" "$(tail -n1 <<<"$said")" "code 1"
  ok "past its time limit: the journal says so" grep -qx "grassfield-backup: the backup is stopped at its time limit" <<<"$said"
  is "past its time limit: the place says why, and since when" "$(json '.destinations[0] | "\(.lastResult) \(.trouble > 0)"')" "timeout true"
  is "past its time limit: no lock is left" "$(ls "$t/usb/Grassfield Backups/locks" | wc -l)" 0
  is "past its time limit: no backup was made" "$(snaps "$t/usb" | jq length)" "$before"
  ok "and the backups before it are whole" env RESTIC_PASSWORD="$key" "$restic" -q -r "$t/usb/Grassfield Backups" check
  gb run --scheduled
  ok "the next run makes the backup" test "$(snaps "$t/usb" | jq length)" -gt "$before"
  is "and the place is good again" "$(json '.destinations[0] | "\(.lastResult) \(.trouble // 0)"')" "ok 0"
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

part_three() {
  folder() { jq -nc --arg p "$t/$1" --argjson more "${2:-{\}}" '{kind: "folder", path: $p} + $more'; } # the request for a place
  bring() { (mkdir -p "$c/new" && cd "$c/new" && RESTIC_PASSWORD=$1 bash -c "$(grep -F "restic -r '$2" "$3" | sed "s|^ *restic|$restic|")" >/dev/null 2>&1; cat "restored$home/f" 2>/dev/null); }
  mkdir -p "$t"/{old,new,shared,shared2,theirs,ours,far,stick}

  echo "the sheet of one place, then of another"
  computer one
  echo "of ada" >"$home/f"
  id=$(gb setup <<<"$(folder old)" | jq -r .id)
  key=$(key "$id")
  gb sheet "$t/stick/sheet.txt" >/dev/null
  gb run
  gb remove "$id" >/dev/null
  id=$(gb setup <<<"$(folder new)" | jq -r .id)
  is "a sheet that opens other backups is not written over" "$(gb sheet "$t/stick/sheet.txt" | jq -r .reason) $(grep -cF "$key" "$t/stick/sheet.txt")" "othersheet 1"
  is "nor saved for that" "$(json '.destinations[0].sheet')" false
  is "under another name it is" "$(gb sheet "$t/stick/second.txt" | jq -r .ok) $(gb sheet "$t/stick/second.txt" | jq -r .ok)" "true true"
  echo "a letter" >"$t/stick/letter.txt"
  is "a file that is not a sheet is the person's to replace" "$(gb sheet "$t/stick/letter.txt" | jq -r .ok)" true
  { echo "of the kitchen"; cat "$t/stick/letter.txt"; } >"$t/stick/changed.txt"
  is "a sheet that was changed by hand is not written over" "$(gb sheet "$t/stick/changed.txt" | jq -r .reason) $(head -1 "$t/stick/changed.txt")" "othersheet of the kitchen"
  # Another program's password in it alone, which only its own form tells; then the spaces that set its lines in, lost in a mail.
  sed -i "s/$(key "$id")/their own words/" "$t/stick/changed.txt"
  is "nor one with a password of another program alone" "$(gb sheet "$t/stick/changed.txt" | jq -r .reason) $(grep -c "their own words" "$t/stick/changed.txt")" "othersheet 1"
  sed 's/^ *//' "$t/stick/letter.txt" >"$t/stick/changed.txt"
  is "nor one whose lines lost their spaces" "$(gb sheet "$t/stick/changed.txt" | jq -r .reason)" othersheet
  rm "$t/stick/changed.txt"
  chmod 000 "$t/stick/letter.txt"
  is "one that cannot be read stays" "$(gb sheet "$t/stick/letter.txt" | jq -r .reason)" readonly
  is "the first sheet still opens the first place" "$(gb setup <<<"$(folder old "$(jq -nc --arg s "$t/stick/sheet.txt" '{sheet: $s, connect: true}')")" | jq -c '[.existing, .sheet]')" "[true,true]"
  is "a sheet in the home is known to be there" "$(gb sheet "$home/sheet.txt" | jq -r .sameDisk) $(gb state | jq -r .sheetHere)" "true $home/sheet.txt"
  gb sheet "$other/sheet.txt" >/dev/null
  is "still, once there is one elsewhere" "$(gb state | jq -r '"\(.sheetHere) \(.sheetAway)"')" "$home/sheet.txt true"
  jq --arg f "$other/sheet.txt" '.sheetAt = [$f] + .sheetAt' "$home/.local/state/grassfield/backup.json" >"$c/j" && cat "$c/j" >"$home/.local/state/grassfield/backup.json"
  is "never the one elsewhere, a disk mounted where one was before" "$(gb state | jq -r .sheetHere)" "$home/sheet.txt"
  gb sheet "$other/sheet.txt" >/dev/null
  is "which is no longer in the list once it is saved there" "$(json '.sheetAt | map(select(startswith("'"$other"'"))) | length')" 0
  gb sheet "$home/sheet 2.txt" >/dev/null
  is "the last of two is named" "$(gb state | jq -r .sheetHere)" "$home/sheet 2.txt"
  rm "$home/sheet 2.txt"
  is "then the one that is still there" "$(gb state | jq -r .sheetHere)" "$home/sheet.txt"
  rm "$home/sheet.txt"
  is "wherever it is on that disk, the one that was used first" "$(gb state | jq -r .sheetHere)" "$t/stick/sheet.txt"
  rm "$t/stick/sheet.txt"
  is "then the one that was saved" "$(gb state | jq -r .sheetHere)" "$t/stick/letter.txt"
  rm -f "$t/stick"/*.txt
  is "until each is moved" "$(gb state | jq -r .sheetHere)" ""
  before=$(cat "$other/sheet.txt")
  is "a sheet that cannot be written whole leaves the one that was there" \
    "$(trap '' XFSZ; ulimit -f 1; gb sheet "$other/sheet.txt" | jq -r .reason) $([[ $(cat "$other/sheet.txt") == "$before" ]] && echo whole)" "readonly whole"

  echo "a sheet that is older than what it is for"
  computer old
  echo "of 2025" >"$home/f"
  mkdir -p "$t"/{one,two}
  gb setup <<<"$(folder one)" >/dev/null
  gb sheet "$t/old.txt" >/dev/null
  gb run
  is "a new sheet is up to date" "$(gb state | jq '.sheetOlder')" false
  gb setup <<<"$(folder two)" >/dev/null
  is "until a place is added with its key, which holds up nothing" "$(gb state | jq '.sheetOlder') $(gb run; json '[.destinations[].lastResult] | join(" ")')" "true ok ok"
  gb sheet "$t/old.txt" >/dev/null
  is "then the sheet names it" "$(gb state | jq '.sheetOlder') $(grep -c "$t/two" "$t/old.txt")" "false 2"
  key=$(key "$(json '.destinations[0].id')")
  rm -r "$home/.local/state/grassfield" "$c/vault.json" # the computer is set up again
  sleep 1
  echo "of 2026" >"$home/f"
  gb setup <<<"$(folder one "$(jq -nc --arg s "$t/old.txt" '{sheet: $s, connect: true}')")" >/dev/null
  gb run
  is "it says so when the computer was set up again" "$(gb state | jq '.sheetOlder') $(json '.destinations[0].lastResult')" "true ok"
  is "a sheet that says where other backups are is not written over" "$(gb sheet "$t/old.txt" | jq -r .reason) $(grep -c "$t/two" "$t/old.txt")" "othersheet 2"
  gb sheet "$t/newer.txt" >/dev/null
  is "and a new one brings back the last backup" "$(gb state | jq '.sheetOlder') $(bring "$key" "$t/one" "$t/newer.txt")" "false of 2026"
  gb sheet "$other/newer.txt" >/dev/null
  rm "$t/newer.txt"
  is "the one that was used is still there, and named" "$(gb state | jq -r '"\(.sheetHere) \(.sheetAway)"')" "$t/old.txt true"

  echo "two computers in one place"
  computer ada
  echo "of ada" >"$home/f"
  id=$(gb setup <<<"$(folder shared)" | jq -r .id)
  key=$(key "$id")
  gb sheet "$t/ada.txt" >/dev/null
  gb run
  computer ben
  echo "of ben" >"$home/f"
  id=$(gb setup <<<"$(folder shared "$(jq -nc --arg s "$t/ada.txt" '{sheet: $s, connect: true}')")" | jq -r .id)
  gb sheet "$t/ben.txt" >/dev/null
  sleep 1
  gb run
  is "each place knows how many are not of this computer" "$(json '.destinations[0].others')" 1
  is "the command of ben's sheet brings ben's files back" "$(bring "$key" "$t/shared" "$t/ben.txt")" "of ben"
  computer ada
  is "that of ada's, hers, although his are newer" "$(bring "$key" "$t/shared" "$t/ada.txt")" "of ada"

  echo "a Vault that lost its keys"
  mv "$c/vault.json" "$c/lost.json"
  id=$(json '.destinations[0].id')
  gb run --scheduled
  is "it is told" "$(json '.destinations[0].lastResult') $(gb setup <<<"$(folder shared2)" | jq -r .reason) $(gb setup <<<"$(folder shared)" | jq -r .reason)" "vault vault vault"
  is "a key that does not open the backups is not taken" "$(gb setup <<<"$(folder shared '{"connect":true,"key":"1234"}')" | jq -r .reason) $(key "$id" 2>/dev/null)" "key "
  is "the sheet gives it back to the place in the list" "$(gb setup <<<"$(folder shared "$(jq -nc --arg s "$t/ada.txt" '{sheet: $s, connect: true}')")" | jq -r .id) $(json '.destinations | length') $(key "$id")" "$id 1 $key"
  is "and nothing waits any more" "$(json '"\(.waiting)\(.destinations[0].lastResult)"')" null
  gb run --scheduled
  is "the backups go on" "$(json '.destinations[0].lastResult')" ok
  is "with its key there, it is in the list already" "$(gb setup <<<"$(folder shared "$(jq -nc --arg s "$t/ada.txt" '{sheet: $s, connect: true}')")" | jq -r .reason)" already

  echo "beside the backups of another program"
  computer cleo
  echo "of cleo" >"$home/f"
  RESTIC_PASSWORD='my own words 1' "$restic" -q -r "$t/theirs/restic" init
  id=$(gb setup <<<"$(folder theirs/restic '{"key":"my own words 1"}')" | jq -r .id)
  a=$(gb setup <<<"$(folder ours)")
  id2=$(jq -r .id <<<"$a")
  key=$(key "$id2")
  ok "a new place gets a key of ours" grep -qE '^([0-9A-HJKMNP-TV-Z]{5}-){5}[0-9A-HJKMNP-TV-Z]{5}$' <<<"$key"
  is "whose sheet is asked for" "$(jq -r .sheet <<<"$a")" false
  gb run
  is "until then the first one has its backups, with the key it had" "$(json '[.destinations[].lastResult] | join(" ")') $(key "$id")" "ok nosheet my own words 1"
  gb sheet "$t/cleo.txt" >/dev/null
  sleep 1
  gb run
  is "then both" "$(json '[.destinations[].lastResult] | join(" ")')" "ok ok"
  is "a third one takes the key of ours, and its sheet" "$(a=$(gb setup <<<"$(folder far)"); jq -r .sheet <<<"$a"; key "$(jq -r .id <<<"$a")")" "true"$'\n'"$key"
  is "a sheet that has both is not written over by one that has one" "$(gb remove "$id" >/dev/null; gb sheet "$t/cleo.txt" | jq -r .reason)" othersheet
  sed 's/^    my own words 1$/my own words 1/' "$t/cleo.txt" >"$t/cleo2.txt"
  is "nor when the line of the other password alone lost its spaces" "$(gb sheet "$t/cleo2.txt" | jq -r .reason) $(grep -c "^my own words 1$" "$t/cleo2.txt")" "othersheet 1"
  mkdir -p "$t/thirty"
  RESTIC_PASSWORD=abcdefghjk0123456789mnpqrstvwx "$restic" -q -r "$t/thirty/restic" init
  is "a password of the form of our keys is tried as it was typed" \
    "$(gb setup <<<"$(folder thirty/restic '{"key":"abcdefghjk0123456789mnpqrstvwx","connect":true}')" | jq -r .existing)" true
  computer dan
  with() { jq -nc --arg s "$t/cleo.txt" '{sheet: $s, connect: true}'; }
  is "one sheet opens each with its own" "$(gb setup <<<"$(folder ours "$(with)")" | jq -r .existing) $(gb setup <<<"$(folder theirs/restic "$(with)")" | jq -r .existing)" "true true"

  echo "what is not saved is said"
  computer eve
  mkdir -p "$home/Documents" "$home/Photos" "$t/eve" "$t/eve2"
  echo x >"$home/Documents/f"
  echo x >"$home/Documents/closed"
  chmod 000 "$home/Documents/closed"
  printf '1 0 8:1 / / rw - ext4 a rw\n2 1 8:2 / %s rw - ext4 b rw\n3 1 8:3 / %s rw - ext4 c rw\n4 1 8:4 / %s rw - ext4 d rw\n5 1 8:5 / %s rw - ext4 e rw\n6 1 0:9 / %s rw - btrfs f rw\n' \
    "$home/Photos" "$home/.cache/x" "$home/Left\\040out/x" "$home/.local/share/containers" "$home/.local/share/containers/storage/btrfs/subvolumes/x" >"$c/mounts"
  gb set <<<"{\"excludes\":[\"$home/Left out\"]}" >/dev/null
  is "the other disks that open in the home, by name" "$(mountinfo=$c/mounts gb state | jq -c .mounts)" "[\"$home/.local/share/containers\",\"$home/Photos\"]"
  id=$(gb setup <<<"$(folder eve)" | jq -r .id)
  key=$(key "$id")
  gb setup <<<"$(folder eve2)" >/dev/null
  gb sheet "$t/eve.txt" >/dev/null
  gb run 2>/dev/null
  is "the files that could not be read, by name, in each place" "$(json '[.destinations[] | "\(.lastResult) \(.unread) \(.unreadNames[0])"] | unique | join(",")')" "ok 1 $home/Documents/closed"
  chmod 600 "$home/Documents/closed"
  gb run
  # Names that an archive could have: 100 of 4,000 bytes that each take six in the file.
  python3 -I - "$home/Documents/long" <<'EOF2'
import os, sys
os.mkdir(sys.argv[1]); os.chdir(sys.argv[1])
have = len(sys.argv[1])
while have + 256 < 3800:
    os.mkdir("\x01" * 255); os.chdir("\x01" * 255); have += 256
for i in range(110):
    os.close(os.open("%03d" % i, os.O_CREAT | os.O_WRONLY, 0))
EOF2
  gb run 2>/dev/null
  is "names of any length never make the settings of the backups too large" \
    "$(json '[.destinations[].unread] | join(" ")') $(gb state | jq .ok) $(($(stat -c %s "$home/.local/state/grassfield/backup.json") < 1000000))" "110 110 true 1"
  python3 -I -c 'import shutil, sys; shutil.rmtree(sys.argv[1])' "$home/Documents/long"
  gb run
  is "until they are read" "$(json '[.destinations[] | "\(.unread)\(.unreadNames)"] | unique | join(",")')" nullnull

  echo "what one year would remove"
  gb set <<<'{"keep":"all"}' >/dev/null
  for m in 05 15 25 35; do # one hour: its last one is kept, and the first of all
    RESTIC_PASSWORD=$key "$restic" -q -r "$t/eve/Grassfield Backups" backup --tag "grassfield,grassfield-$(json .owner)" --time "$(date -d '700 days ago' +%F) 09:$m:00" "$home" 2>/dev/null
  done
  RESTIC_PASSWORD=$key "$restic" -q -r "$t/eve/Grassfield Backups" backup --time "$(date -d '4 years ago' '+%F %T')" "$home" 2>/dev/null
  mv "$t/eve2" "$t/gone"
  before=$(snaps "$t/eve" | jq length)
  a=$(gb older)
  is "a place that is not there is named" "$(jq -c .unknown <<<"$a")" '["eve2"]'
  is "nothing goes by asking" "$(snaps "$t/eve" | jq length)" "$before"
  gb set <<<'{"keep":"year"}' >/dev/null
  gb run
  is "as many go as was said" "$(jq -r .count <<<"$a") $((before + 1 - $(snaps "$t/eve" | jq length)))" "2 2"

  echo "the settings of the backups are damaged"
  echo '{"version":1,"dest' >"$home/.local/state/grassfield/backup.json"
  is "it is said, once" "$(gb run --scheduled 2>&1 | grep -c '^notification: The backups have stopped') $(gb run --scheduled 2>&1 | grep -c '^notification') $(gb state | jq -r .reason)" "1 0 state"
  is "they are put aside" "$(gb repair | jq -r .ok) $(cat "$home/.local/state/grassfield"/backup-damaged-*.json) $(gb state | jq -c .destinations)" 'true {"version":1,"dest []'
  is "and the places set up again with the sheet" "$(gb setup <<<"$(folder eve "$(jq -nc --arg s "$t/eve.txt" '{sheet: $s, connect: true}')")" | jq -r .existing) $(gb run; json '.destinations[0].lastResult')" "true ok"
  is "good ones stay where they are" "$(gb repair | jq -r .ok) $(json '.destinations | length')" "false 1"

  echo "what opens the place itself"
  computer far
  mkdir -p "$home/.local/state/grassfield"
  jq -nc --arg r "$(printf '%064d' 0)" '{version: 1, destinations: [
    {id: "00000001", kind: "s3", name: "Storage", endpoint: "https://s3.example.org", bucket: "files", folder: "f"},
    {id: "00000002", kind: "sftp", name: "Attic — Paris", host: "nas.example", port: 2222, user: "ada", folder: "f"},
    {id: "00000003", kind: "smb", name: "Drive", host: "nas.example", share: "all", user: "ada", folder: "f"},
    {id: "00000004", kind: "webdav", name: "Files", endpoint: "https://cloud.example.org/dav", user: "ada", folder: "f"},
    {id: "00000005", kind: "rclone", name: "Cloud", remote: "drive", folder: "f"}] | map(. + {repository: $r})}' >"$home/.local/state/grassfield/backup.json"
  jq -nc --arg k "$key" '[range(1; 6) | {key: "0000000\(.)", value: ({key: $k, accessKey: "AKNAME", secretKey: "hush-1", password: "hush-2"} | tojson)}] | from_entries' >"$c/vault.json"
  is "a sheet for servers is saved, and saved again" "$(gb sheet "$t/far.txt" | jq -r .ok) $(gb sheet "$t/far.txt" | jq -r .ok)" "true true"
  ok "with the port of a server" grep -qF "  • Attic — Paris — sftp://ada@nas.example:2222/f" "$t/far.txt"
  sed -i 's|sftp://ada@nas.example:2222/f$|ada@nas.example:f|' "$t/far.txt"
  is "also over one of rc18, which had no port there" "$(gb sheet "$t/far.txt" | jq -r .ok)" true
  sed -i 's|:2222/f$|:22022/f|' "$t/far.txt"
  is "not over one that says another port" "$(gb sheet "$t/far.txt" | jq -r .reason)" othersheet
  for line in "Storage: the access key and the secret key" "Attic — Paris: an SSH key" "Drive: the name and the password" "Files: the name and the password" "Cloud: the sign-in"; do
    ok "it says what else is needed ($line)" grep -qF "  • $line" "$t/far.txt"
  done
  ok "and holds none of it" bash -c "! grep -qE 'AKNAME|hush' '$t/far.txt'"
  ok "nothing of the kind for a folder" bash -c "! grep -qF 'You also need' '$t/eve.txt'"
}

# Each part in a process and a folder of its own.
for part in one two three; do
  (trap - EXIT; t=$top/$part && mkdir "$t" && "part_$part" && exit $((fails > 0))) >"$top/$part.out" 2>&1 &
  pids+=($!)
done
rc=0
for pid in "${pids[@]}"; do wait "$pid" || rc=1; done
cat "$top"/{one,two,three}.out
echo
if ((rc)); then echo "FAIL backup: $(cat "$top"/*.out | grep -c '^  FAIL') failed"; exit 1; fi
echo "PASS backup"
