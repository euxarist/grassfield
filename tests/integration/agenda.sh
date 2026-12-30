#!/usr/bin/env bash
# grassfield-agenda (ADR-0113; docs/specs/agenda.md, "Tests") against a small calendar server on the loopback: the finding of the calendars,
# a wrong password, what is not read twice, a server that is down, lies or never ends, where the password goes, and what is kept.
# Nothing real is touched: a development process with its own state folder and a test Vault (ADR-0019).
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root" || exit 1
command -v jq >/dev/null || { echo "SKIP agenda: jq is not installed"; exit 0; }
[[ -n ${GRASSFIELD_AGENDA_BIN:-} ]] || apps/agenda/build-direct.sh >/dev/null || { echo "FAIL agenda: build"; exit 1; }
bin=${GRASSFIELD_AGENDA_BIN:-$root/.dev/build/grassfield-agenda}
t=$(mktemp -d)
servers=()
trap 'kill "${servers[@]}" 2>/dev/null; rm -rf "$t"' EXIT

fails=0
is() { if [[ $2 == "$3" ]]; then printf '  PASS %s\n' "$1"; else printf '  FAIL %s: "%s", not "%s"\n' "$1" "$2" "$3"; fails=$((fails + 1)); fi; }
agenda() {
  env -i PATH="$PATH" HOME="$t" TZ=Europe/Paris GRASSFIELD_DEV=1 GRASSFIELD_STATE_HOME="$t/state" GRASSFIELD_AGENDA_VAULT="$t/vault.json" "$bin" "$@" 2>>"$t/said"
}
# serve NAME [--tls CERT KEY]: a server for the folder $t/NAME; its port in $port.
serve() {
  local dir=$t/$1
  shift
  mkdir -p "$dir/calendars" "$dir/feeds"
  python3 -I tests/fixtures/calendar-server.py "$dir" "$@" >"$dir/port" 2>"$dir/errors" &
  servers+=($!)
  for _ in $(seq 100); do
    [[ -s $dir/port ]] && break
    sleep 0.05
  done
  port=$(cat "$dir/port")
}
day() { date -d "$1" +%Y%m%d; }
# event FILE UID TITLE START [LINE...]: one calendar object.
event() {
  local file=$1 uid=$2 title=$3 start=$4
  shift 4
  {
    printf 'BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//test//EN\r\nBEGIN:VEVENT\r\nUID:%s\r\nSUMMARY:%s\r\nDTSTART:%s\r\n' "$uid" "$title" "$start"
    (($#)) && printf '%s\r\n' "$@"
    printf 'END:VEVENT\r\nEND:VCALENDAR\r\n'
  } >"$file"
}
titles() { agenda events --from "$(date +%F)" --days "${1:-7}" | jq -r '[.events[].title] | join(",")'; }
since() { tail -n +"$((mark + 1))" "$t/$1/log"; } # what the server was asked since the last mark
mark() { mark=$(wc -l <"$t/$1/log"); }
state() { agenda accounts | jq -r ".accounts[${2:-0}].$1"; }
add() { agenda add <<<"$(jq -nc --arg k "$1" --arg a "$2" --arg u "${3:-}" --arg p "${4:-}" '{kind:$k,address:$a,user:$u,password:$p}')"; }

serve one
one=$port
c=$t/one/calendars
mkdir -p "$c/work" "$c/home" "$c/tasks"
echo "Work & more" >"$c/work/name"
echo 1 >"$c/work/ctag"
echo 1 >"$c/home/ctag"
event "$c/work/standup@work.ics" a Stand-up "$(day today)T080000Z" "DTEND:$(day today)T081500Z" "RRULE:FREQ=DAILY" \
  "DESCRIPTION:Private words\\nhttps://meet.google.com/abc-defg-hij" "ATTENDEE;PARTSTAT=TENTATIVE:mailto:ewa@example.test" "ATTENDEE;PARTSTAT=ACCEPTED:mailto:other@example.test"
event "$c/work/review.ics" b Review "$(day tomorrow)T100000Z"
event "$c/home/dinner.ics" c Dinner "$(day tomorrow)T190000Z"
event "$c/tasks/x.ics" d Task "$(day tomorrow)T190000Z"

# A server that sends one byte a second, for ever: beside the rest, it takes the 20 s that one request may.
serve slow
echo slow >"$t/slow/mode"
mkdir -p "$t/slow/state"
(
  began=$SECONDS
  why=$(env -i PATH="$PATH" HOME="$t" GRASSFIELD_DEV=1 GRASSFIELD_STATE_HOME="$t/slow/state" GRASSFIELD_AGENDA_VAULT="$t/slow/vault.json" "$bin" add \
    <<<"{\"kind\":\"address\",\"address\":\"http://127.0.0.1:$port/feeds/x.ics\"}" | jq -r .why)
  echo "$why $((SECONDS - began >= 15 && SECONDS - began <= 30))" >"$t/slow/answer"
) &
slow=$!

echo "a server"
mkdir -p "$t/state/agenda" && chmod 755 "$t/state/agenda" # Settings, which watches the folder, may have made it first
is "no account: nothing" "$(agenda accounts) $(agenda refresh) $(titles)" '{"accounts":[]} {"accounts":[],"changed":false} '
is "a wrong password" "$(add caldav "http://127.0.0.1:$one" ewa@example.test wrong)" '{"ok":false,"why":"refused"}'
is "and nothing is kept of it" "$(agenda accounts)" '{"accounts":[]}'
is "nowhere" "$(add caldav "http://127.0.0.1:1" ewa@example.test right)" '{"ok":false,"why":"unreachable"}'
is "not without TLS" "$(add caldav "http://localhost:$one" ewa@example.test right) $(add caldav "http://example.test" a b)" '{"ok":false,"why":"plain"} {"ok":false,"why":"plain"}'
is "not an address" "$(add caldav "ftp://x" a b) $(add caldav "" a b)" '{"ok":false,"why":"address"} {"ok":false,"why":"address"}'
is "a name in the address is refused" "$(add caldav "https://ewa:right@127.0.0.1:$one" a b | jq -r .why)" address
is "found from its name alone" "$(add caldav "http://127.0.0.1:$one" ewa@example.test right | jq -c '[.ok, .account.state, [.account.calendars[].name]]')" '[true,"ok",["home","Work & more"]]'
id=$(state id)
is "its events, today and tomorrow" "$(titles 2)" "Stand-up,Stand-up,Review,Dinner"
is "the meeting, the own answer" "$(agenda events --from "$(date +%F)" --days 1 | jq -c '.events[0] | [.link, .answer, .calendar]')" '["https://meet.google.com/abc-defg-hij","tentative","Work & more"]'
is "twice the same" "$(add caldav "http://127.0.0.1:$one/dav/" EWA@example.test right)" '{"ok":false,"why":"known"}'
is "no password in the state, nor what others wrote" "$(grep -rlE 'right|Private|other@' "$t/state")" ""
is "the password is in the Vault" "$(jq -r --arg i "$id" '.[$i]' "$t/vault.json")" right
is "for the person only" "$(stat -c %a "$t/state/agenda" "$t"/state/agenda/*.json | sort -u | xargs)" "600 700"

echo "nothing is read twice"
mark one
is "nothing changed" "$(agenda refresh | jq .changed)" false
is "one question for all the calendars" "$(since one)" "PROPFIND /dav/calendars/ewa/ auth"
event "$c/work/review.ics" b "Review moved" "$(day tomorrow)T110000Z"
echo 2 >"$c/work/ctag"
mark one
is "one event changed" "$(agenda refresh "$id" | jq .changed) $(titles 2)" "true Stand-up,Stand-up,Review moved,Dinner"
is "it alone is read" "$(since one | grep asked)" "asked 1"
rm "$c/work/review.ics"
echo 3 >"$c/work/ctag"
mark one
is "one event is gone" "$(agenda refresh | jq .changed) $(titles 2)" "true Stand-up,Stand-up,Dinner"
is "and nothing is read" "$(since one | grep asked)" ""
for f in "$t"/state/agenda/"$id"-*.json; do jq -c '.day = "2020-01-01"' "$f" >"$t/x" && cat "$t/x" >"$f"; done
mark one
is "another day: the days that are kept move, unchanged events are not read" "$(agenda refresh | jq .changed) $(since one | grep -c REPORT) $(since one | grep asked)" "false 2 "

echo "calendars that are not shown"
work=$(agenda accounts | jq -r '.accounts[0].calendars[] | select(.name != "home") | .id')
is "one is hidden" "$(agenda show "$id" "$work" off | jq -c '[.ok, .changed]') $(titles 2)" "[true,true] Dinner"
is "nothing of it is kept" "$(find "$t/state/agenda" -name "*$work*" | wc -l)" 0
mark one
agenda refresh >/dev/null
is "it is not read" "$(since one)" "PROPFIND /dav/calendars/ewa/ auth"
agenda show "$id" "$work" on >/dev/null
is "shown again, read again" "$(agenda refresh | jq .changed) $(titles 2)" "true Stand-up,Stand-up,Dinner"
is "one that is not there" "$(agenda show "$id" nope on | jq -c '[.ok, .changed]')" "[false,false]"

echo "a server that fails"
for mode in down error html doctype; do
  echo $mode >"$t/one/mode"
  is "$mode: the last events stay" "$(agenda refresh | jq -c '[.changed, .accounts[0].state]') $(titles 2)" '[false,"unreachable"] Stand-up,Stand-up,Dinner'
done
echo refuse >"$t/one/mode"
is "the password is refused: the last events stay" "$(agenda refresh | jq -r '.accounts[0].state') $(titles 2)" "refused Stand-up,Stand-up,Dinner"
: >"$t/one/mode"
mark one
is "it is not tried again every half hour" "$(agenda refresh | jq -r '.accounts[0].state') $(since one)" "refused "
is "but when a person asks" "$(agenda refresh --asked "$id" | jq -r '.accounts[0].state')" ok
echo refuse >"$t/one/mode" && agenda refresh >/dev/null && : >"$t/one/mode"
is "a new password, of the same account" "$(agenda add <<<"{\"id\":\"$id\",\"password\":\"wrong\"}" | jq -r .why) $(agenda add <<<"{\"id\":\"$id\",\"password\":\"right\"}" | jq -c '[.ok, .account.id == "'"$id"'", .account.state]')" 'refused [true,true,"ok"]'
is "and its calendars are the same" "$(state 'calendars | length') $(titles 2)" "2 Stand-up,Stand-up,Dinner"
jq '.locked = true' "$t/vault.json" >"$t/x" && cat "$t/x" >"$t/vault.json"
mark one
is "a closed Vault: nobody is asked, nothing is sent" "$(agenda refresh | jq -r '.accounts[0].state') $(since one) $(titles 2)" "locked  Stand-up,Stand-up,Dinner"
is "until a person asks" "$(agenda refresh --asked | jq -r '.accounts[0].state')" ok
jq 'del(.locked)' "$t/vault.json" >"$t/x" && cat "$t/x" >"$t/vault.json"

echo "where the password goes"
serve two
two=$port
echo "/.well-known/caldav http://127.0.0.1:$two/dav/" >"$t/one/redirect"
echo "/ http://127.0.0.1:$two/dav/" >>"$t/one/redirect"
echo "/remote.php/dav/ http://127.0.0.1:$two/dav/" >>"$t/one/redirect"
is "a redirection to another server is not followed" "$(add caldav "http://127.0.0.1:$one" other@example.test right | jq -r .why) $(cat "$t/two/log" 2>/dev/null)" "address "
: >"$t/one/redirect"
echo "http://127.0.0.1:$two/dav/calendars/ewa/" >"$t/one/home"
is "nor calendars that it says are elsewhere" "$(agenda remove "$id" | jq -c '[.ok, .left, (.accounts | length)]') $(add caldav "http://127.0.0.1:$one" ewa@example.test right | jq -r .why) $(cat "$t/two/log" 2>/dev/null)" "[true,false,0] address "
rm "$t/one/home"
is "an account that is removed leaves nothing" "$(find "$t/state/agenda" -name "*-*" -printf "%f ") $(jq -c . "$t/vault.json")" " {}"
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$t/key" -out "$t/cert" -days 2 -subj /CN=127.0.0.1 -addext subjectAltName=IP:127.0.0.1 2>/dev/null
serve tls --tls "$t/cert" "$t/key"
is "a certificate nobody vouches for" "$(add caldav "https://127.0.0.1:$port" ewa@example.test right | jq -r .why) $(add address "https://127.0.0.1:$port/feeds/x.ics" | jq -r .why) $(cat "$t/tls/log" 2>/dev/null)" "certificate certificate "

echo "a subscribed address"
f=$t/one/feeds
{
  printf 'BEGIN:VCALENDAR\r\nX-WR-CALNAME:Ewa\\, private\r\n'
  printf 'BEGIN:VEVENT\r\nUID:old\r\nSUMMARY:Long ago\r\nDTSTART:20200101T100000Z\r\nEND:VEVENT\r\n'
  printf 'BEGIN:VEVENT\r\nUID:f\r\nSUMMARY:Fair\r\nDTSTART;VALUE=DATE:%s\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n' "$(day tomorrow)"
} >"$f/secret-key.ics"
address="http://127.0.0.1:$one/feeds/secret-key.ics"
mark one
is "added, by its own name" "$(add address "$address" | jq -c '[.ok, .account.name, .account.host, .account.calendars]')" '[true,"Ewa, private","127.0.0.1",[{"id":"only","name":"Ewa, private","shown":true}]]'
is "its events" "$(titles)" Fair
is "nothing of the past is kept" "$(grep -rl "Long ago" "$t/state")" ""
is "the address is in the Vault alone" "$(grep -rl secret-key "$t/state") $(grep -c secret-key "$t/vault.json") $(agenda accounts | grep -c secret-key)" " 1 0"
is "twice the same" "$(add address "$address" | jq -r .why)" known
mark one
is "not read again when it is the same" "$(agenda refresh | jq -c '[.changed, .accounts[0].state]') $(since one | awk '{print $1, $2, NF}')" '[false,"ok"] GET /feeds/secret-key.ics 3'
printf 'hello\n' >"$f/other.ics"
is "a page is not a calendar" "$(add address "http://127.0.0.1:$one/feeds/other.ics" | jq -r .why) $(add address "http://127.0.0.1:$one/feeds/none.ics" | jq -r .why)" "nothing address"
echo "/feeds/moved.ics /feeds/there.ics" >"$t/one/redirect"
echo "/feeds/away.ics http://127.0.0.1:$two/feeds/there.ics" >>"$t/one/redirect"
event "$f/there.ics" m Moved "$(day tomorrow)T100000Z"
event "$t/two/feeds/there.ics" m Moved "$(day tomorrow)T100000Z"
is "its server may send elsewhere" "$(add address "http://127.0.0.1:$one/feeds/moved.ics" | jq .ok)" true
is "but not to another server of this computer or of its network (the internet: tst_web.cpp)" "$(add address "http://127.0.0.1:$one/feeds/away.ics" | jq -r .why) $(cat "$t/two/log" 2>/dev/null)" "address "
rm "$f/secret-key.ics"
is "an address that was withdrawn" "$(agenda refresh | jq -r '.accounts[0].state') $(titles)" "refused Fair,Moved"
head -c 40000000 /dev/zero >"$f/huge.ics"
is "a text without end" "$(add address "http://127.0.0.1:$one/feeds/huge.ics" | jq -r .why)" unreachable
: >"$t/one/redirect"

echo "a file"
event "$t/f.ics" z Concert "$(day tomorrow)T200000Z"
is "added" "$(add file "$t/f.ics" | jq -c '[.ok, .account.kind, .account.name]') $(titles)" '[true,"file","f"] Fair,Moved,Concert'
event "$t/f.ics" z "Concert moved" "$(day tomorrow)T200000Z"
is "read again" "$(agenda refresh "$(state id 2)" | jq .changed) $(titles)" "true Fair,Moved,Concert moved"
rm "$t/f.ics"
is "gone: the last events stay" "$(agenda refresh "$(state id 2)" | jq -r '.accounts[2].state') $(titles)" "unreachable Fair,Moved,Concert moved"
mkfifo "$t/p.ics"
is "a pipe is not a file" "$(add file "$t/p.ics" | jq -r .why) $(add file /dev/zero | jq -r .why) $(add file relative.ics | jq -r .why)" "address address address"

echo "what is kept is damaged"
echo "{" >"$t/state/agenda/accounts.json"
is "no account is invented" "$(agenda accounts)" '{"accounts":[]}'
event "$t/g.ics" z New "$(day tomorrow)T200000Z"
is "the next change puts it aside" "$(add file "$t/g.ics" | jq .ok) $(find "$t/state/agenda" -name "*damaged*" | wc -l)" "true 1"
is "no word of any of it was written elsewhere" "$(cat "$t/said")" ""
wait "$slow"
is "a server that never ends is left" "$(cat "$t/slow/answer")" "unreachable 1"
is "wrong questions" "$(agenda events --from today --days 3; echo $?) $(agenda events --from 2026-12-30 --days 63; echo $?) $(agenda; echo $?)" "2 2 2"

((fails == 0)) && echo "PASS agenda" || echo "FAIL agenda: $fails"
exit $((fails > 0))
