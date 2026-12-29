#!/usr/bin/env bash
# What grassfield-backup never loses (ADR-0104 sections 3, 5 and 6; docs/specs/backup.md, "Tests"), against the real restic on scratch
# homes: what a restore in place leaves alone, a restore that is stopped, killed or without room, names that are not text, items that cannot
# be read; the locks and the backups of the other computers of a place; a clock that was wrong, a place that is damaged; the current version
# of a file when the older one cannot come; the recovery sheet; what restic and ssh are given.
# Nothing real is touched: a development process with its own HOME and a test Vault (ADR-0019). SKIP without restic. The part on a full disk
# also runs on a real one when GRASSFIELD_TEST_SMALL is a folder on a file system of 30 to 80 MB.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root" || exit 1
real=$(command -v restic) || { echo "SKIP backup_safety: restic is not installed"; exit 0; }
command -v jq >/dev/null || { echo "SKIP backup_safety: jq is not installed"; exit 0; }
command -v gcc >/dev/null || { echo "SKIP backup_safety: gcc is not installed"; exit 0; }
[[ -n ${GRASSFIELD_BACKUP_BIN:-} ]] || apps/backup/build-direct.sh >/dev/null || { echo "FAIL backup_safety: build"; exit 1; }
bin=${GRASSFIELD_BACKUP_BIN:-$root/.dev/build/grassfield-backup}
restic=$real

t=$(mktemp -d)
top=$t
trap 'chmod -R u+rwx "$top" 2>/dev/null; rm -rf "$top"' EXIT
# shellcheck source=tests/integration/backup-lib.sh
. tests/integration/backup-lib.sh
gcc -shared -fPIC -o "$t/renames.so" tests/integration/backup_renames.c -ldl || { echo "FAIL backup_safety: backup_renames.c"; exit 1; }

# A place for the present computer: its backups in $place/Grassfield Backups. Sets id and key.
place() {
  place=$t/$1
  mkdir -p "$place"
  id=$(gb setup <<<"$(jq -nc --arg p "$place" --arg n "$1" --arg k "${2:-}" '{kind:"folder",path:$p,name:$n} + if $k == "" then {} else {key:$k} end')" | jq -r .id)
  key=$(key "$id")
  gb sheet "$c/sheet.txt" >/dev/null # not on the disk of the place
}
own() { RESTIC_PASSWORD=$key "$real" -q -r "$place/Grassfield Backups" "$@"; }
newest() { gb snapshots "$id" | jq -r '.snapshots[0].id'; }
back() { want "$id" "$snapshot" "$1" "${2:-[]}" >/dev/null; gb run-restore 2>>"$c/said"; }
last() { json ".lastRestore.$1"; }
missed() { json '.lastRestore.missedNames // [] | sort | join(",")'; }
random() { head -c "$1" /dev/urandom; }
sum() { sha256sum <"$1" | cut -c1-16; }

echo "what a restore in place leaves alone"
computer a
mkdir -p "$home"/{.local/share/keyrings,.config,Documents/Sub,Music} "$t/big"
echo old >"$home/.local/share/keyrings/login.keyring"
echo old >"$home/.local/share/other"
echo old >"$home/.config/settings"
echo old >"$home/Documents/Sub/f"
echo old >"$home/Music/song"
place usb-a
gb run
snapshot=$(newest)
# Folders of the backup that are links to folders now, and a file where a folder was.
mv "$home/.local/share" "$t/big/share" && ln -s "$t/big/share" "$home/.local/share"
mv "$home/.local/state" "$t/big/state" && ln -s "$t/big/state" "$home/.local/state"
mv "$home/Music" "$t/big/Music" && ln -s "$t/big/Music" "$home/Music"
echo now >"$home/.local/share/keyrings/login.keyring"
echo now >"$home/Music/song"
back place
is "a link to a folder stays, with the Vault behind it" "$(readlink "$home/.local/share") $(cat "$home/.local/share/keyrings/login.keyring")" "$t/big/share now"
is "the settings of the backups stay" "$(readlink "$home/.local/state") $(gb state | jq '.destinations | length')" "$t/big/state 1"
is "a folder moved to another disk stays there" "$(readlink "$home/Music") $(cat "$home/Music/song")" "$t/big/Music now"
is "and all that is said" "$(last reason) $(missed)" " .local/share,.local/state,Music"
rm -r "$home/Documents" && echo "my only copy" >"$home/Documents"
back place '["Documents/Sub"]'
is "a chosen folder whose own folder is a file now: the file stays" "$(cat "$home/Documents") $(missed)" "my only copy Documents"
rm "$home/Documents" && mkdir -p "$t/big/Documents/Sub" && echo now >"$t/big/Documents/Sub/f" && ln -s "$t/big/Documents" "$home/Documents"
back place '["Documents/Sub"]'
is "a chosen folder behind a link: what is there stays" "$(readlink "$home/Documents") $(cat "$home/Documents/Sub/f") $(missed)" "$t/big/Documents now Documents"

computer b
mkdir -p "$home/.local" "$t/once" "$home/team"
ln -s "$t/once" "$home/.local/share"
echo old >"$home/team/f"
chmod 755 "$home" "$home/team"
place usb-b
gb run
snapshot=$(newest)
rm "$home/.local/share" && mkdir -p "$home/.local/share/keyrings" && echo now >"$home/.local/share/keyrings/login.keyring"
chmod 700 "$home" "$home/team"
echo changed >"$home/team/f"
back place
is "a link of the backup never takes the place of the folder of the Vault" "$(cat "$home/.local/share/keyrings/login.keyring") $(missed)" "now .local/share"
is "the folders of today keep their rights" "$(cat "$home/team/f") $(mode "$home") $(mode "$home/team")" "old 700 700"
back new
is "a new folder is private" "$(mode "$(last folder)")" 700
is "nothing replaces the Vault from Files either" "$(gb put <<<"$(jq -nc --arg d "$id" --arg s "$snapshot" --arg p "$home/.local/share" '{destination:$d,snapshot:$s,path:$p,target:$p,taken:1,mode:"replace"}')" | jq -r .reason)" kept

# Thousands of items to bring back: restic is asked for their folders, and what else these hold stays as it is today.
computer many
mkdir -p "$home"/{Pictures,Work/2026/client/report}
(cd "$home/Pictures" && seq 5100 | xargs touch)
for one in Work/2026/client/report/f Work/2026/notes Work/diary top; do echo old >"$home/$one"; done
place usb-many
gb run
snapshot=$(newest)
rm "$home/Pictures"/*
for one in Work/2026/client/report/f Work/2026/notes Work/diary top; do echo "today, longer" >"$home/$one"; done
back place '["Pictures","Work/2026/client/report"]'
is "what was chosen is back" "$(find "$home/Pictures" -type f | wc -l) $(cat "$home/Work/2026/client/report/f") $(last replaced)" "5100 old 1"
is "and nothing that was not" "$(cat "$home/Work/2026/notes" "$home/Work/diary" "$home/top" | sort | uniq -c | xargs)" "3 today, longer"

echo "a program that ran as its owner"
computer suid
mkdir -p "$home/team"
echo x >"$home/program"
echo x >"$home/team/program"
chmod 4755 "$home/program"
chmod 2755 "$home/team/program"
chmod 2775 "$home/team"
place usb-suid
gb run
snapshot=$(newest)
rm "$home/program" "$home/team/program"
rmdir "$home/team"
back place
is "comes back as a file like any other; a folder keeps its group" "$(mode "$home/program") $(mode "$home/team/program") $(mode "$home/team")" "755 755 2775"
back new
new=$(last folder)
is "in a new folder too" "$(mode "$new/program") $(mode "$new/team/program") $(mode "$new/team")" "755 755 2775"
chmod 4755 "$home/program"
file=$(gb put <<<"$(jq -nc --arg d "$id" --arg s "$snapshot" --arg p "$home/program" '{destination:$d,snapshot:$s,path:$p,target:$p,taken:1798329912349,mode:"beside"}')" | jq -r .path)
is "and beside the current one" "$(mode "$file") $(mode "$home/program")" "755 4755"

echo "names that are not text"
computer c
name=$'caf\xe9.txt' folder=$'d\xe9p'
mkdir -p "$home/D" "$home/$folder"
echo old >"$home/D/$name"
echo old >"$home/$folder/plain"
place usb-c
gb run
snapshot=$(newest)
echo "changed, longer" >"$home/D/$name"
rm -r "${home:?}/$folder" && echo "a file now" >"$home/$folder"
back place
is "they come back" "$(last reason)$(cat "$home/D/$name") $(cat "$home/$folder/plain")" "old old"
is "and what they replace is aside" "$(cat "$(last folder)/D/$name") $(cat "$(last folder)/$folder")" "changed, longer a file now"

echo "a restore that ends in the middle"
slow=$t/slow-restic
printf '#!/bin/bash\ncase " $* " in *" --dry-run "*) ;; *" restore "*) exec %q --limit-download 3000 "$@" ;; esac\nexec %q "$@"\n' "$real" "$real" >"$slow"
chmod 700 "$slow"
computer d
mkdir -p "$home/D"
random 20M >"$home/D/film"
echo old >"$home/D/note"
echo old >"$home/D/gone"
cp "$home/D/film" "$t/film.old"
cp "$home/D/note" "$t/note.old"
place usb-d
gb run
snapshot=$(newest)
random 22M >"$home/D/film"
cp "$home/D/film" "$t/film.now"
echo today >"$home/D/note"
cp "$home/D/note" "$t/note.now"
rm "$home/D/gone"
for signal in TERM KILL; do
  want "$id" "$snapshot" place '[]' >/dev/null
  restic=$slow gb run-restore 2>>"$c/said" &
  for _ in $(seq 400); do grep -qs '"phase":"restore"' "$c/run/grassfield/backup-progress.json" && break; sleep 0.05; done
  sleep 1
  kill -"$signal" "$(jq -r .pid "$c/run/grassfield/backup-progress.json")"
  wait $! 2>/dev/null
  is "$signal while it reads: nothing of the home changed" "$(cmp "$home/D/film" "$t/film.now" 2>&1)$(cat "$home/D/note")$(ls "$home/D" | wc -l)" today2
  rm -f "$c/run/grassfield/backup-progress.json"
done
is "it is known that it was interrupted" "$(last reason)" interrupted
is "and said once, by the next hourly run" "$(gb run --scheduled 2>&1 | grep -c '^notification: The restore was interrupted') $(gb run --scheduled 2>&1 | grep -c interrupted)" "1 0"
first_id=$id
for n in 1 2 3 4 5; do
  for kind in "" plain; do
    computer "d$n$kind"
    mkdir -p "$home/D" && cp "$t/film.now" "$home/D/film" && echo today >"$home/D/note"
    place usb-d "$key"
    want "$id" "$snapshot" place '["D"]' >/dev/null
    preload=$t/renames.so renames="$kind kill=$n" gb run-restore 2>>"$c/said"
    wrong=""
    for f in film note; do
      if [[ -e $home/D/$f ]]; then
        s=$(sum "$home/D/$f") n1=$(sum "$t/$f.now") o1=$(sum "$t/$f.old")
        if [[ $s == "$o1" ]]; then [[ $(sum "$(last folder)/D/$f") == "$n1" ]] || wrong+=" $f: today's is lost"
        elif [[ $s != "$n1" ]]; then wrong+=" $f: neither one"; fi
      else wrong+=" $f: gone"; fi
    done
    [[ ! -e $home/D/gone || $(cat "$home/D/gone") == old ]] || wrong+=" gone: half"
    is "killed after move $n${kind:+ (no exchange)}: each file is whole, today's or the older one" "$wrong" ""
    [[ -z $kind ]] || continue
    is "  and the folder is written down" "$(last reason) $(basename "$(last folder)" | cut -c1-21)" "interrupted Replaced by a restore"
  done
done
computer d
id=$first_id
no_room=$t/full-restic
printf '#!/bin/bash\ncase " $* " in *" --dry-run "*) ;; *" restore "*) while (($# > 1)); do [[ $1 == --target ]] && head -c 1M /dev/zero >"$2/half"; shift; done\n  echo "Fatal: write: no space left on device" >&2; exit 1 ;; esac\nexec %q "$@"\n' "$real" >"$no_room"
chmod 700 "$no_room"
want "$id" "$snapshot" place '[]' >/dev/null
restic=$no_room gb run-restore 2>>"$c/said"
is "no room: nothing changed, and which disk is full" "$(last reason) $(cat "$home/D/note") $(last folder)$(ls -A "$home" | grep -c grassfield-restore)" "homefull today 1"
if [[ -n ${GRASSFIELD_TEST_SMALL:-} ]]; then
  (
    t=$GRASSFIELD_TEST_SMALL
    computer full
    t=$top
    mkdir -p "$home/D"
    random 15M >"$home/D/film"
    place usb-full
    gb run
    snapshot=$(newest)
    random 16M >"$home/D/film"
    was=$(sum "$home/D/film")
    rm -rf "$home/.cache"
    head -c 200M /dev/zero >"$GRASSFIELD_TEST_SMALL/fill" 2>/dev/null
    truncate -s -5M "$GRASSFIELD_TEST_SMALL/fill"
    back place
    is "a home that is really full: nothing changed" "$(last reason) $(sum "$home/D/film")$(last folder)" "homefull $was"
    rm -rf "$GRASSFIELD_TEST_SMALL"/*
    exit "$fails"
  ) || fails=$((fails + 1))
else
  echo "  SKIP a home that is really full: GRASSFIELD_TEST_SMALL is not set"
fi
touch -d '2 days ago' "$home"/.grassfield-restore-*
gb run --scheduled 2>>"$c/said"
is "what an interrupted restore left goes a day later" "$(find "$home" -name '.grassfield-restore-*' | wc -l) $(json '.unfinished | length')" "0 0"

# "Everything, until the space runs out", when it did: the old ones go only when that is enough.
if [[ -n ${GRASSFIELD_TEST_SMALL:-} ]]; then
  echo "old backups that would go for nothing"
  mkdir -p "$GRASSFIELD_TEST_SMALL/history"
  find "$GRASSFIELD_TEST_SMALL/history" -mindepth 1 -delete
  size=$(($(stat -f -c '%a * %S / 1024' "$GRASSFIELD_TEST_SMALL")))
  base=150 image=0 video=450 # thousandths of the disk
  part() { head -c $((size * $1 / 1000))K /dev/urandom; }
  disk() { gb setup <<<"$(jq -nc --arg p "$1" '{kind:"folder",path:$p,name:"Disk"}')" | jq -r .id; }
  count() { gb snapshots "$id" | jq '.snapshots | length'; }
  enter() { cp "$c/video" "$home/video"; }
  leave() { mv "$home/video" "$c/was"; }
  also() { :; } # before each backup, given its number
  # name, backups, the first with a large file and the first without it, copy: from another place
  history() {
    computer "$1"
    mkdir -p "$c/first"
    find "$GRASSFIELD_TEST_SMALL/history" -mindepth 1 -delete # those of the one before
    [[ ${5:-} != copy ]] || disk "$c/first" >/dev/null
    id=$(disk "$GRASSFIELD_TEST_SMALL/history")
    gb sheet "$c/sheet.txt" >/dev/null
    gb set <<<'{"keep":"all"}' >/dev/null
    part "$base" >"$home/base"
    part "$image" >"$home/image"
    part "$video" >"$c/video"
    for i in $(seq "$2"); do
      part 2 >"$home/notes"
      [[ $i != "$3" ]] || enter
      [[ $i != "$4" ]] || leave
      also "$i"
      gb run 2>>"$c/said"
    done
  }
  twice() { # two runs: how the last place is, and the backups in it
    gb run 2>>"$c/said"
    printf '%s %s, ' "$(json '.destinations[-1].lastResult')" "$(count)"
    gb run 2>>"$c/said"
    printf '%s %s\n' "$(json '.destinations[-1].lastResult')" "$(count)"
  }
  for how in direct copy; do
    history "back-$how" 12 2 4 "$how"
    cp "$c/video" "$home/video" # it is back, and only old backups hold it
    part 420 >"$home/new"
    is "a file that only the oldest hold is back, with one that does not fit beside it ($how)" "$(twice)" "full 12, full 12"
    history "long-$how" 12 2 11 "$how"
    cp "$c/video" "$home/video"
    part 420 >"$home/new"
    is "nearly all hold it, but not the newest ($how)" "$(twice)" "full 12, full 12"
    # What the newest one holds stays there, under another name or changed in a part, and is not sent again: the old ones make the room. If
    # one of the two were counted, that would not be enough. (In the first backup, the large file would share restic's files with them.)
    base=200 image=200 video=300 history "moved-$how" 6 2 4 "$how"
    mkdir "$home/elsewhere"
    mv "$home/base" "$home/elsewhere/renamed"
    printf 'changed' | dd of="$home/image" bs=1 seek=100000 conv=notrunc 2>/dev/null
    printf 'and longer' >>"$home/image"
    part 410 >"$home/new"
    gb run 2>>"$c/said"
    ok "a file that was moved, one that changed in a part, and one that fits when the oldest go ($how: $(count) are left)" test "$(json '.destinations[-1].lastResult') $(($(count) >= 3))" = "ok 1"
  done
  # The disk has backups that the first place gave up since: those made meanwhile are copied with the new one, and count.
  history fewer 6 2 4 copy
  mv "$GRASSFIELD_TEST_SMALL/history" "$GRASSFIELD_TEST_SMALL/away"
  part 250 >"$home/between"
  gb run 2>>"$c/said"
  rm "$home/between"
  gb run 2>>"$c/said"
  mv "$GRASSFIELD_TEST_SMALL/away" "$GRASSFIELD_TEST_SMALL/history"
  place=$c/first key=$(key "$(json '.destinations[0].id')")
  own forget --group-by '' --keep-last 2 >/dev/null
  part 620 >"$home/new"
  is "one that fits, but not with those to copy before it" "$(twice)" "full 6, full 6"
  # What tells a file from another one: here its size, its place or its name would say that the newest backup holds it, or that none does.
  enter() { [[ -e $c/piece.a ]] || split -a 1 -n 3 "$c/video" "$c/piece."; cp -p "$c"/piece.* "$home"; }
  leave() { rm "$home"/piece.*; }
  history pieces 6 2 5
  enter
  part 420 >"$home/new"
  is "three pieces of one size are not one file" "$(twice)" "full 6, full 6"
  enter() { cp -p "$c/video" "$home/video"; }
  leave() { rm "$home/video"; }
  also() { [[ $1 != 1 ]] || part 250 >"$home/other"; }
  base=100 video=250 history same 6 2 5
  enter
  part 420 >"$home/new"
  is "nor is another one of that size, which stays" "$(twice)" "full 6, full 6"
  also() { :; }
  enter() { cp -p "$c/video" "$home/box.img"; }
  leave() { part 300 >"$home/box.img"; }
  base=100 video=300 history image 6 2 5
  enter
  part 320 >"$home/new"
  is "nor is a disk image as it was before, where the newest one is" "$(twice)" "full 6, full 6"
  enter() { cp -p "$c/video" "$home/"$'\xc9t\xe9.mov'; }
  leave() { rm "$home/"$'\xc9t\xe9.mov'; }
  history latin 6 2 5
  enter
  part 420 >"$home/new"
  is "a file whose name is not text counts" "$(twice)" "full 6, full 6"
  enter() { cp -p "$c/video" "$home/video"; }
  leave() { rm "$home/video"; }
  history holes 6 2 3
  part 420 >"$home/new"
  truncate -s 200M "$home/vm.img"
  part 10 | dd of="$home/vm.img" bs=1M seek=100 conv=notrunc 2>/dev/null
  gb run 2>>"$c/said"
  ok "the holes of a virtual machine's disk do not: the old ones make the room ($(count) are left)" test "$(json '.destinations[-1].lastResult') $(($(count) >= 2))" = "ok 1"
  # Nearly all of many backups hold what must go: one run does not get there, the next one does.
  history rounds 24 2 22
  part 420 >"$home/new"
  is "a run that did not get to the room leaves the rest to the next one" "$(twice)" "full 4, ok 4"
  # A disk that says it has room and refuses all the same: whatever is wrong with the count, that must stay cheap.
  refusing=$t/refusing-restic
  {
    printf '#!/bin/bash\n[[ ! -e %q || " $* " != *" backup "* || " $* " == *" --dry-run "* ]] || { echo "Fatal: unable to save snapshot: no space left on device" >&2; exit 1; }\n' "$t/refuse"
    printf 'exec %q "$@"\n' "$real"
  } >"$refusing"
  chmod 700 "$refusing"
  also() {
    [[ $1 != 5 ]] || part 80 >"$home/while"
    [[ $1 != 8 ]] || rm "$home/while"
  }
  base=50 history refused 12 2 4
  part 600 >"$home/new"
  touch "$t/refuse"
  is "only what would have made the room that was counted goes" "$(restic=$refusing twice)" "full 9, full 9"
  part 880 >"$home/new"
  is "and no more in the next runs, whatever they count" "$(restic=$refusing twice)" "full 9, full 9"
  rm "$t/refuse"
  gb run 2>>"$c/said"
  is "nor when the old ones would make the room" "$(json '.destinations[-1].lastResult') $(count)" "full 9"
  gb set <<<'{"keep":"year"}' >/dev/null
  gb set <<<'{"keep":"all"}' >/dev/null
  gb run 2>>"$c/said"
  ok "until the person changes what is kept ($(count) are left)" test "$(json '.destinations[-1].lastResult') $(($(count) < 9))" = "ok 1"
  jq '.destinations[-1].gaveUp = true' "$home/.local/state/grassfield/backup.json" >"$c/x" && cat "$c/x" >"$home/.local/state/grassfield/backup.json"
  gb run 2>>"$c/said"
  is "or a backup works there" "$(json '.destinations[-1] | "\(.lastResult) \(.gaveUp)"')" "ok null"
  find "$GRASSFIELD_TEST_SMALL/history" -mindepth 1 -delete
else
  echo "  SKIP a full disk: GRASSFIELD_TEST_SMALL is not set"
fi

echo "items that cannot be read"
computer e
mkdir -p "$home/D"
random 6M >"$home/D/film"
echo old >"$home/D/note"
place usb-e
gb run
snapshot=$(newest)
pack=$(find "$place/Grassfield Backups/data" -type f -size +5M)
cp "$pack" "$t/pack"
chmod 600 "$pack"
printf garbage | dd of="$pack" bs=1 seek=$(($(stat -c %s "$pack") / 2)) conv=notrunc status=none
echo today >"$home/D/film"
echo today >"$home/D/note"
back place
is "in place: the others come back, it stays as it is and is named" "$(last reason)$(cat "$home/D/note") $(head -c 40 "$home/D/film" | tr -cd a-z) $(missed)" "old today D/film"
back new
is "in a new folder: the same" "$(last reason)$(ls "$(last folder)/D") $(missed)" "note D/film"
mkdir -p "$t/usb-e2"
id2=$(gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/usb-e2\",\"name\":\"Second\"}" | jq -r .id)
told=$(gb run 2>&1 | grep '^notification')
is "a damaged place is not copied from: the other one is backed up to" "$(json '[.destinations[] | .lastResult] | join(" ")') $(gb snapshots "$id2" | jq '.snapshots | length')" "ok ok 1"
is "and it is known to be damaged" "$(json '[.destinations[] | .damaged // 0] | join(" ")')" "1 0"
is "which is said" "$told" "notification: Damaged backups in “usb-e” | Some files may not come back from there. Settings › General › Backups says what to do."
cat "$t/pack" >"$pack"
gb run 2>>"$c/said"
is "read whole again at the next run" "$(json '.destinations[0].damaged // 0')" 0
# The monthly verification of a place that has everything it needs to go on.
truncate -s -1M "$pack"
edit '.destinations[0].lastCheck = 1'
is "damage that the verification finds is said" "$(gb run 2>&1 | grep -c '^notification: Damaged backups in “usb-e”') $(json '.destinations[0] | "\(.lastResult) \(.damaged)"')" "1 ok 1"
edit '.destinations[0].lastCheck = 1'
is "once" "$(gb run 2>&1 | grep -c '^notification') $(json '.destinations[0].damaged')" "0 1"
cat "$t/pack" >"$pack"
edit '.destinations[0].lastCheck = 1'
gb run 2>>"$c/said"
is "until it is whole again" "$(json '.destinations[0].damaged // 0')" 0

echo "a disk that is pulled out while it is read"
pulled=$t/pulled-restic # at $t/when, the data of $t/pull cannot be read any more, and the folder is gone once restic has said so
cat >"$pulled" <<SH
#!/bin/bash
pull=\$(cat "$t/pull" 2>/dev/null) when=\$(cat "$t/when" 2>/dev/null)
if [[ -n \$pull && " \$* " == *" \$when "* && -d \$pull ]]; then
  mv "\$pull/data" "\$pull.data"
  "$real" "\$@"
  rc=\$?
  mv "\$pull" "\$pull.out"
  exit \$rc
fi
exec "$real" "\$@"
SH
chmod +x "$pulled"
plug() { rm "$t/pull"; mv "$1.out" "$1" && mv "$1.data" "$1/data"; }
computer pulled
random 300000 >"$home/film"
place usb-pulled
mkdir -p "$t/usb-pulled2"
gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/usb-pulled2\",\"name\":\"Second\"}" >/dev/null
echo "$place/Grassfield Backups" >"$t/pull"
echo copy >"$t/when"
is "during the copy to another place: no damage is told" "$(restic=$pulled gb run 2>&1 | grep -c '^notification: Damaged') $(json '[.destinations[] | "\(.damaged // 0)\(.lastResult)"] | join(" ")')" "0 0ok 0ok"
plug "$place/Grassfield Backups"
gb run 2>>"$c/said"
edit '.destinations[0].lastCheck = 1'
echo "$place/Grassfield Backups" >"$t/pull"
echo check >"$t/when"
is "nor during the verification, which is made at the next run" "$(restic=$pulled gb run 2>&1 | grep -c '^notification: Damaged') $(json '.destinations[0] | "\(.damaged // 0) \(.lastCheck)"')" "0 0 1"
plug "$place/Grassfield Backups"
gb run 2>>"$c/said"
is "and finds it whole" "$(json '.destinations[0] | "\(.damaged // 0) \(.lastCheck > 1)"')" "0 true"

echo "the volumes that btrfs keeps inside the home"
# GRASSFIELD_TEST_BTRFS: a folder on btrfs where this account may write.
if [[ -n ${GRASSFIELD_TEST_BTRFS:-} ]] && command -v btrfs >/dev/null; then
  on=$(mktemp -d "$GRASSFIELD_TEST_BTRFS/home.XXXXXX")
  computer volumes
  rmdir "$home" && ln -s "$on" "$home" && home=$on
  mkdir -p "$home/Documents" "$home/.cache"
  for one in "VM été" Documents/deep Documents/deep/deeper .cache/x; do btrfs subvolume create "$home/$one" >/dev/null; echo x >"$home/$one/f"; done
  echo x >"$home/Documents/f"
  place usb-volumes
  gb sheet "$home/sheet.txt" >/dev/null # the other one is on the disk of the place
  gb run
  is "they are not in the backup" "$(own ls latest --json | jq -r 'select(.type == "file") | .path' | grep -v '/\.local/' | sort | xargs)" "$home/Documents/f $home/sheet.txt"
  is "and named" "$(gb state | jq -c .mounts)" "$(jq -nc --arg h "$home" '[$h + "/Documents/deep", $h + "/VM été"]')"
  btrfs subvolume delete "$home/Documents/deep/deeper" "$home/Documents/deep" "$home/VM été" "$home/.cache/x" >/dev/null 2>&1
  rm -rf "$on"
else
  echo "  SKIP the volumes of btrfs: no folder in GRASSFIELD_TEST_BTRFS"
fi

echo "the other computers of a place"
quick=$t/quick-restic # nobody waits five minutes for a lock here
{
  printf '#!/bin/bash\na=()\nfor x in "$@"; do [[ $x == 5m ]] && x=1s; a+=("$x"); done\n'
  # The date of the locks: the one in $t/old-lock, and of a year ago when it is empty.
  printf 'if [[ -e %q ]] && [[ " $* " == *" cat lock "* ]]; then d=$(<%q); set -o pipefail; %q "${a[@]}" | sed -E "s/(\\"time\\": *\\")[^\\"]*/\\1${d:-2026-01-01T00:00:00Z}/"; exit; fi\n' "$t/old-lock" "$t/old-lock" "$real"
  printf 'exec %q "${a[@]}"\n' "$real"
} >"$quick"
chmod 700 "$quick"
computer f
echo f >"$home/f"
place usb-f
gb run
due() { jq '.destinations[0].lastPrune = 0' "$home/.local/state/grassfield/backup.json" >"$c/x" && cat "$c/x" >"$home/.local/state/grassfield/backup.json"; }
mkdir "$t/other" && random 60M >"$t/other/large"
# Another computer of the same name is at work: here its process cannot be seen (it has ended), its lock says it is not old.
RESTIC_PASSWORD=$key "$real" -q -r "$place/Grassfield Backups" --limit-upload 8000 backup "$t/other" &
written() { find "$place/Grassfield Backups/data" -type f -size +1M ! -name '*-tmp-*' | wc -l; }
for _ in $(seq 400); do (($(written) >= 1)) && break; sleep 0.05; done
kill -KILL $!
wait $! 2>/dev/null
locks() { find "$place/Grassfield Backups/locks" -type f | wc -l; }
packs=$(written)
due
restic=$quick gb run 2>>"$c/said"
is "a lock of this half hour stays, and what was written with it" "$(json '.destinations[0].lastResult') $(locks) $((packs > 0 && $(written) == packs))" "ok 1 1"
touch "$t/old-lock"
due
restic=$quick gb run 2>>"$c/said"
is "its date alone is not enough: the clock of the other computer may be wrong" "$(locks)" 1
touch -d '2 hours ago' "$place/Grassfield Backups/locks"/*
find "$place/Grassfield Backups/data" -name '*-tmp-*' -exec touch -d '2 days ago' {} + # what it was writing when it was killed
due
# The clock that says so may be wrong too, this one: a program at work writes its lock again within five minutes, and until then loses nothing.
restic=$quick gb run 2>>"$c/said"
is "an old one goes, and nothing else in the same run" "$(json '.destinations[0].lastResult') $(locks) $(($(written) == packs))" "ok 0 1"
due
restic=$quick gb run 2>>"$c/said"
is "nor in one that comes just after" "$(json '.destinations[0].lastResult') $(($(written) == packs))" "ok 1"
later() { jq 'del(.destinations[0].unlocked, .destinations[0].barred) | .destinations[0].lastPrune = 0' "$home/.local/state/grassfield/backup.json" >"$c/x" && cat "$c/x" >"$home/.local/state/grassfield/backup.json"; }
later # ten minutes have gone (tst_logic.cpp: how they are counted)
restic=$quick gb run 2>>"$c/said"
is "ten minutes later, what no backup holds" "$(locks) $(find "$place/Grassfield Backups/data" -type f -size +1M | wc -l)" "0 0"
# The lock of a program that removes things, taken for old: a backup made now could count on what it is removing.
own backup --tag other "$t/other"
removing() { # the lock of one that removes and was killed
  RESTIC_PASSWORD=$key "$real" -q -r "$place/Grassfield Backups" --limit-download 2000 check --read-data >/dev/null 2>&1 &
  # The lock itself: restic writes it under a name with -tmp- first, which counts for nothing if it is killed there.
  for _ in $(seq 400); do (($(find "$place/Grassfield Backups/locks" -type f ! -name '*-tmp-*' | wc -l) == 1)) && break; sleep 0.05; done
  kill -KILL $!
  wait $! 2>/dev/null
}
removing
touch -d '2 hours ago' "$place/Grassfield Backups/locks"/*
restic=$quick gb run 2>>"$c/said"
is "the lock of one that removes: no backup in the same run" "$(json '.destinations[0].lastResult') $(locks)" "busy 0"
restic=$quick gb run 2>>"$c/said"
is "nor just after" "$(json '.destinations[0].lastResult')" busy
later
restic=$quick gb run 2>>"$c/said"
is "but ten minutes later" "$(json '.destinations[0].lastResult')" ok
# A lock that nobody writes again, and that says no true date: it goes too, half an hour later, and the place serves again.
run() { restic=$quick gb run 2>>"$c/said"; json '.destinations[0].lastResult'; }
age() { touch -d "$1" "$place/Grassfield Backups/locks"/*; }
echo 2031-01-01T00:00:00Z >"$t/old-lock"
removing
is "a lock dated in 2031, written just now: it stays" "$(run) $(locks)" "busy 1"
age '2 hours ago'
is "half an hour later it goes, and nothing else in the same run" "$(run) $(locks)" "busy 0"
later
is "ten minutes later, the backup" "$(run)" ok
removing
age 2031-01-01
is "its file dated in 2031 too: it stays the first time it is seen" "$(run) $(locks)" "busy 1"
is "nor does it go just after" "$(run) $(locks)" "busy 1"
seen() { jq 'del(.destinations[0].undatedSince)' "$home/.local/state/grassfield/backup.json" >"$c/x" && cat "$c/x" >"$home/.local/state/grassfield/backup.json"; }
seen # half an hour has gone
is "still the same half an hour later: it goes" "$(run) $(locks)" "busy 0"
later
is "and the backup comes back" "$(run)" ok
rm "$t/old-lock"
damaged() { # a lock that a disk or a server lost a part of
  random 180 >"$c/damaged"
  mv "$c/damaged" "$place/Grassfield Backups/locks/$1"
}
name=$(random 8 | sha256sum | cut -c1-64)
damaged "$name"
is "a damaged lock of this half hour stays" "$(run) $(locks)" "busy 1"
age '2 hours ago'
is "a damaged lock that is old goes" "$(run) $(locks)" "busy 0"
later
is "and does not stop the backups for ever" "$(run)" ok
damaged x
mv "$place/Grassfield Backups/locks"/{x,"$(sha256sum <"$place/Grassfield Backups/locks/x" | cut -c1-64)"}
age '2 hours ago'
is "nor one that is not of this place's key" "$(run) $(locks)" "busy 0"
later
: >"$place/Grassfield Backups/locks/$name"
age '2 hours ago'
is "an empty one, which restic does not mind, goes too" "$(run) $(locks)" "ok 0"
later
is "and the place is tidied again" "$(run) $(json '.destinations[0].lastPrune > 0')" "ok true"
# What cannot be read is not damaged.
damaged "$name"
age '2 hours ago'
chmod 000 "$place/Grassfield Backups/locks/$name"
run >/dev/null
is "a lock that this account may not read stays" "$(locks)" 1
mv "$place/Grassfield Backups/locks/$name" "$c/damaged"
# Two computers of one name: what one no longer keeps is its own.
owner=$(json .owner)
for m in 05 15 25 35; do # one hour: its last one is kept, and the first of all
  for whose in "$owner" fedcba9876543210; do
    echo "$whose $m" >"$home/f"
    own backup --tag "grassfield,grassfield-$whose" --time "$(date -d '3 days ago' +%F) 09:$m:00" "$home" 2>/dev/null
  done
done
gb run
is "a tidying only takes the backups of its own computer" "$(gb snapshots "$id" | jq -c '[.snapshots[] | select(.time < now * 1000 - 86400000) | .own] | group_by(.) | map(length)')" "[4,2]"

# A home that was copied to a second computer, with its state and its Vault: two computers from then on.
for m in 05 15 25; do
  own backup --tag "grassfield,grassfield-$owner" --time "$(date -d '4 days ago' +%F) 09:$m:00" "$home" 2>/dev/null
done
theirs() { own snapshots --json --tag "grassfield-$owner" | jq length; }
count=$(theirs)
cp -a "$t/f" "$t/copied"
rm "$t/copied/machine-id"
computer copied
is "in a copied home, the backups are the other computer's" "$(gb snapshots "$id" | jq -c '[.snapshots[].own] | unique')" "[false]"
echo copied >"$home/f"
gb run
is "it makes its own, and removes none of the other's" "$([[ $(json .owner) != "$owner" ]] && echo new) $(theirs) $(gb snapshots "$id" | jq '[.snapshots[] | select(.own)] | length')" "new $count 1"
gb run
is "and stays itself after that" "$(gb snapshots "$id" | jq '[.snapshots[] | select(.own)] | length')" 2

echo "a clock that was wrong"
computer g
echo one >"$home/f"
place usb-g
gb run
id2=$(mkdir -p "$t/usb-g2" && gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/usb-g2\",\"name\":\"Second\"}" | jq -r .id)
own backup --tag "grassfield,grassfield-$(json '.owner // "0123456789abcdef"')" --time "2031-01-01 00:00:00" "$home"
echo two >"$home/f"
gb run
is "a backup dated years ahead does not stop the copies" "$(gb snapshots "$id2" | jq '.snapshots | length')" 2
nothing=$t/nothing-restic
printf '#!/bin/bash\ncase " $* " in *" copy "* | *" backup "*) [[ $* == *usb-g2* ]] && exit 0 ;; esac\nexec %q "$@"\n' "$real" >"$nothing"
chmod 700 "$nothing"
was=$(json '.destinations[1].lastSuccess')
sleep 1
restic=$nothing gb run 2>>"$c/said"
is "a copy that is not there is not a success" "$(json '.destinations[1] | "\(.lastResult) \(.lastSuccess)"')" "failed $was"
# Each place says for itself that it is late.
jq --argjson late "$(date -d '9 days ago' +%s)000" '.destinations[1].lastSuccess = $late' "$home/.local/state/grassfield/backup.json" >"$c/x" && cat "$c/x" >"$home/.local/state/grassfield/backup.json"
is "a place that is late is named, once" "$(restic=$nothing gb run 2>&1 | grep -c '^notification: No recent backup in “Second”') $(restic=$nothing gb run 2>&1 | grep -c '^notification')" "1 0"

echo "the version of a file"
computer h
mkdir -p "$home/D/in" "$home/.local/share"
echo old >"$home/D/f"
place usb-h
gb run
snapshot=$(newest)
echo current >"$home/D/f"
put() { gb put <<<"$(jq -nc --arg d "$id" --arg s "$snapshot" --arg p "$1" --arg t "$2" --arg m "$3" '{destination:$d,snapshot:$s,path:$p,target:$t,taken:1798329912349,mode:$m}')"; }
trash() { find "$home/.local/share/Trash" -type f 2>/dev/null | wc -l; }
is "the older one cannot take its place: the current one is back, and not in the Trash" \
  "$(preload=$t/renames.so renames=refuse put "$home/D/f" "$home/D/f" replace | jq -r .reason) $(cat "$home/D/f") $(trash)" "readonly current 0"
is "a file system that knows no flag" "$(preload=$t/renames.so renames=plain put "$home/D/f" "$home/D/f" replace | jq -r .trashed) $(cat "$home/D/f") $(trash)" "true old 2"
is "“..” and “.” are not a file" "$(put "$home/D/.." "$home/D/f" replace | jq -r .reason) $(put "$home/D/f" "$home/D/in/../f" beside | jq -r .reason) $(gb fetch "$id" "$snapshot" "$home/D/." | jq -r .reason) $(gb list "$id" "$snapshot" "$home/D/.." | jq -r .reason)" \
  "request request request request"
is "and nothing moved" "$(cat "$home/D/f") $(ls -A "$home/D" | wc -l)" "old 2"
gb fetch "$id" "$snapshot" "$home/D/f" >/dev/null
gb run
is "what was only looked at stays a day" "$(find "$home/.cache/grassfield/backup-preview" -type f | wc -l)" 1
touch -d '2 days ago' "$home/.cache/grassfield/backup-preview"/*
gb run
is "and goes by itself" "$(find "$home/.cache/grassfield/backup-preview" -type f | wc -l)" 0

echo "the recovery sheet"
is "not with the backups" "$(gb sheet "$place/sheet.txt" | jq -r .reason) $(gb sheet "$place/Grassfield Backups/sheet.txt" | jq -r .reason)" "onplace onplace"
ln -s "$place" "$home/link"
is "nor through a link" "$(gb sheet "$home/link/sheet.txt" | jq -r .reason)" onplace
is "nothing was written there" "$(find "$place" -name 'sheet*' | wc -l)" 0
is "elsewhere it is saved" "$(gb sheet "$t/elsewhere.txt" | jq -r .ok)" true

echo "what restic and ssh are given"
spy=$t/spy-restic
printf '#!/bin/bash\n{ printf "%%s\\n" "$@"; echo "core $(ulimit -c)"; } >>%q\nexec %q "$@"\n' "$t/given" "$real" >"$spy"
chmod 700 "$spy"
mkdir -p "$home/Private folder"
gb set <<<"{\"excludes\":[\"$home/Private folder\"]}" >/dev/null
(ulimit -c unlimited 2>/dev/null; restic=$spy gb run)
ok "no core file, wherever it is started" bash -c "grep -q '^core 0$' '$t/given' && ! grep '^core' '$t/given' | grep -qv '^core 0$'"
ok "the folders left out are not in its arguments" bash -c "! grep -qF 'Private folder' '$t/given'"
is "and they are left out" "$(own ls --recursive latest "$home" | grep -c 'Private folder')" 0
mkdir "$t/path"
printf '#!/bin/bash\nprintf "%%s\\n" "$*" >%q\nexit 255\n' "$t/ssh" >"$t/path/ssh"
chmod 700 "$t/path/ssh"
PATH=$t/path:$PATH gb setup <<<'{"kind":"sftp","host":"nas.example","user":"ada"}' >/dev/null 2>&1
ok "ssh forwards nothing" grep -qE 'ForwardAgent=no .*ClearAllForwardings=yes' "$t/ssh"
is "a server without encryption has to be accepted" "$(gb setup <<<'{"kind":"s3","endpoint":"http://127.0.0.1:9","bucket":"files","accessKey":"a","secretKey":"b"}' 2>/dev/null | jq -r .reason)" plain
ok "then it is tried" test "$(gb setup <<<'{"kind":"s3","endpoint":"http://127.0.0.1:9","bucket":"files","accessKey":"a","secretKey":"b","plain":true}' 2>/dev/null | jq -r .reason)" != plain

echo
if ((fails)); then echo "FAIL backup_safety: $fails failed"; exit 1; fi
echo "PASS backup_safety"
