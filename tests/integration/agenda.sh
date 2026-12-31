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
home=$t/state vault=$t/vault.json
agenda() {
  env -i PATH="$PATH" HOME="$t" TZ=Europe/Paris GRASSFIELD_DEV=1 GRASSFIELD_STATE_HOME="$home" GRASSFIELD_AGENDA_VAULT="$vault" "$bin" "$@" 2>>"$t/said"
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

# Another one, whose answer takes minutes to read: its reader stops at the time it may take, and the next account is read.
serve names
mkdir -p "$t/names/calendars/work"
event "$t/names/later.ics" l Before "$(day tomorrow)T100000Z"
(
  home=$t/names/state vault=$t/names/vault.json
  add caldav "http://127.0.0.1:$port" ewa@example.test right >/dev/null
  add file "$t/names/later.ics" >/dev/null
  event "$t/names/later.ics" l After "$(day tomorrow)T100000Z"
  echo names >"$t/names/mode"
  echo "$(agenda refresh | jq -c '[.changed, [.accounts[].state]]') $(titles 2)" >"$t/names/answer"
) &
names=$!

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
is "a text without end" "$(add address "http://127.0.0.1:$one/feeds/huge.ics" | jq -r .why)" unreadable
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

echo "one account does not take the place of the others"
home=$t/many vault=$t/many.json
python3 -I - "$t" "$(day today)" "$(day tomorrow)" <<'PY'
import sys
from pathlib import Path

folder, today, tomorrow = Path(sys.argv[1]), sys.argv[2], sys.argv[3]


def write(name, body):
    (folder / f"{name}.ics").write_text(f"BEGIN:VCALENDAR\r\n{body}END:VCALENDAR\r\n", newline="")


def event(uid, start, more="", title="x"):
    return f"BEGIN:VEVENT\r\nUID:{uid}\r\nSUMMARY:{title}\r\nDTSTART{start}\r\n{more}END:VEVENT\r\n"


part = "BEGIN:STANDARD\r\nDTSTART:19000101T000000\r\nTZOFFSETFROM:+0100\r\nTZOFFSETTO:+0100\r\nRRULE:FREQ=YEARLY\r\nEND:STANDARD\r\n"
write("zone", "BEGIN:VTIMEZONE\r\nTZID:Nowhere/X\r\n" + part * 20000 + "END:VTIMEZONE\r\n" + event(1, f";TZID=Nowhere/X:{tomorrow}T090000"))
write("never", "".join(event(i, ":20200101T090000Z", "RRULE:FREQ=YEARLY;BYMONTH=2;BYMONTHDAY=30\r\n" * 4) for i in range(250)) + event("own", f":{tomorrow}T110000Z", title="Beside"))
times = "BYHOUR=" + ",".join(map(str, range(24))) + ";BYMINUTE=" + ",".join(map(str, range(60))) + ";BYSECOND=" + ",".join(map(str, range(60)))
write("costly", event(1, ":20200101T090000Z", f"RRULE:FREQ=YEARLY;BYDAY=MO,TU,WE,TH,FR,SA,SU;{times};BYSETPOS=-1\r\n"))
write("full", "".join(event(i, f":{today}T{i // 3600 % 24:02d}{i // 60 % 60:02d}{i % 60:02d}Z") for i in range(5000)))
write("healthy", event(1, f":{tomorrow}T120000Z", title="Mine"))
# Beside its other events: one each minute, and many exceptions, on clocks with a long name and with a very long one.
beside = event("own", f":{tomorrow}T110000Z", title="Still")
exceptions = lambda size, count: f"EXDATE;TZID={'A' * size}:" + ",".join(["20260101T000000"] * count) + "\r\n"
write("minutes", event("m", f":{today}T000000Z", "RRULE:FREQ=MINUTELY\r\n") + beside)
write("names", "".join(event(i, f":{today}T000000Z", exceptions(190, 4000)) for i in range(140)) + "".join(event("n", f":{today}T000000Z", f"RECURRENCE-ID:20200101T00000{n}Z\r\n" + exceptions(32000, 2040) * 5) for n in (1, 2)) + beside)
PY
# There are more minutes than an answer has room for. The names take about the two seconds that an account may take: a fast computer has the time for
# all 143 of them, and then nothing is missing and nothing is said.
for name in minutes names; do
  whole=$([[ $name == names ]] && echo 143 || echo 10081)
  add file "$t/$name.ics" >/dev/null
  is "one event does not take the place of the others: $name" "$(agenda events --from "$(date +%F)" --days 7 \
    | jq -c --argjson whole "$whole" '[[.events[].title | select(. == "Still")], (.partial | length) == (if (.events | length) < $whole then 1 else 0 end)]')" '[["Still"],true]'
  agenda remove "$(state id)" >/dev/null
done
for name in zone never costly full healthy; do add file "$t/$name.ics" >/dev/null; done
since=$SECONDS
agenda events --from "$(date +%F)" --days 7 >"$t/answer"
is "the answer comes" "$((SECONDS - since < 20))" 1
is "the others are whole" "$(jq -r '[.events[].title | select(. != "x")] | join(",")' "$t/answer")" "Beside,Mine"
is "as many as there is room for" "$(jq '.events | length' "$t/answer")" 2000
is "what is not whole is said" "$(jq -r --slurpfile a <(agenda accounts) '.partial as $p | [$a[0].accounts[] | select(.id | IN($p[])) | .name] | join(",")' "$t/answer")" "zone,never,costly,full"
is "without them, nothing is missing" "$(for _ in 1 2 3 4; do agenda remove "$(state id)" >/dev/null; done; agenda events --from "$(date +%F)" --days 7 | jq -c '[.partial, [.events[].title]]')" '[[],["Mine"]]'

echo "a calendar of many events"
serve crowd
mkdir -p "$t/crowd/calendars/work"
python3 -I - "$t/crowd/calendars/work" "$(day today)" "$(day tomorrow)" <<'PY'
import sys
folder, *days = sys.argv[1:]
part = lambda kind, month, start, end: f"BEGIN:{kind}\r\nDTSTART:16010101T020000\r\nTZOFFSETFROM:{start}\r\nTZOFFSETTO:{end}\r\nRRULE:FREQ=YEARLY;BYDAY=-1SU;BYMONTH={month}\r\nEND:{kind}\r\n"
zone = "BEGIN:VTIMEZONE\r\nTZID:Customized Time Zone\r\n" + part("STANDARD", 10, "+0200", "+0100") + part("DAYLIGHT", 3, "+0100", "+0200") + "END:VTIMEZONE\r\n"
event = lambda uid, title, start, more="": f"BEGIN:VEVENT\r\nUID:{uid}\r\nSUMMARY:{title}\r\nDTSTART{start}\r\n{more}END:VEVENT\r\n"
def write(name, inner):
    with open(f"{folder}/{name}.ics", "w", newline="") as f:
        f.write(f"BEGIN:VCALENDAR\r\nVERSION:2.0\r\n{inner}END:VCALENDAR\r\n")
for i in range(400):
    write(f"own{i}", zone + event(f"o{i}", "Own", f";TZID=Customized Time Zone:{days[i % 2]}T100000"))
    write(f"daily{i}", event(f"d{i}", "Daily", ";TZID=Europe/Paris:20160104T110000", f"RRULE:FREQ=DAILY;UNTIL={days[0]}T235959Z\r\n"))
write("crowd", "".join(event(f"c{i}", "Crowd", f":{days[0]}T090000Z") for i in range(2100)))
PY
is "each is there, beside an object that holds two thousand" "$(home=$t/crowd/state vault=$t/crowd/vault.json
  add caldav "http://127.0.0.1:$port" ewa@example.test right | jq -c .ok
  agenda events --from "$(date +%F)" --days 7 | jq -c '[(.events | length), ([.events[].title] | map(select(. == "Own")) | length), ([.events[].title] | map(select(. == "Daily")) | length), (.partial | length)]')" $'true\n[2000,400,400,1]'

echo "an hour is never guessed"
python3 -I - "$t/hours.ics" "$(day tomorrow)" <<'PY'
import sys
part = lambda kind, start, end, day: f"BEGIN:{kind}\r\nDTSTART:19700101T020000\r\nTZOFFSETFROM:{start}\r\nTZOFFSETTO:{end}\r\nRRULE:FREQ=YEARLY;BYMINUTE=0;BYHOUR=2;BYDAY={day}\r\nEND:{kind}\r\n"
event = lambda title, start, more="": f"BEGIN:VEVENT\r\nUID:{title}\r\nSUMMARY:{title}\r\nDTSTART{start}\r\n{more}END:VEVENT\r\n"
at, tz = f"{sys.argv[2]}T100000", ";TZID=Kolkata Office:"
with open(sys.argv[1], "w", newline="") as f:
    f.write("BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VTIMEZONE\r\nTZID:Kolkata Office\r\n" + part("STANDARD", "+0530", "+0530", "1SU;BYMONTH=11") + "END:VTIMEZONE\r\n"
            + event("Described", tz + at) + event("Nobody", ";TZID=Head Office:" + at) + event("System", ";TZID=Asia/Kolkata:" + at)
            + event("Exception", tz + at, "RRULE:FREQ=DAILY;COUNT=2\r\nEXDATE;TZID=Head Office:" + at + "\r\n") + "END:VCALENDAR\r\n")
PY
is "what nobody can say the hour of is not shown, and that is said" "$(home=$t/hours vault=$t/hours.json
  add file "$t/hours.ics" >/dev/null
  agenda events --from "$(date +%F)" --days 7 | jq -c '[([.events[] | .title + (.start / 1000 | todate | .[10:16])] | sort), (.partial | length)]')" '[["DescribedT04:30","ExceptionT04:30","SystemT04:30"],1]'

echo "each account has a reader of its own"
: >"$t/one/mode"
is "a server, after a file" "$(add caldav "http://127.0.0.1:$one" ewa@example.test right | jq .ok)" true
event "$t/last.ics" z Last "$(day tomorrow)T130000Z"
add file "$t/last.ics" >/dev/null
event "$t/last.ics" z "Last moved" "$(day tomorrow)T130000Z"
id=$(state id 1)
# asked_for LOG: waits for the first line of a server's log.
asked_for() {
  for _ in $(seq 200); do
    [[ -s $1 ]] && return
    sleep 0.05
  done
}
# held N [ARGUMENT...]: a refresh that waits for its server, until $t/one/releaseN is there; its reader's process in $reader, its own in $refreshing.
held() {
  rm -f "$t/one/release$1" "$t/one/log"
  echo "hold$1" >"$t/one/mode"
  shift
  { agenda refresh "$@" >"$t/held"; } 2>/dev/null &
  refreshing=$!
  asked_for "$t/one/log"
  reader=$(pgrep -f "refresh-one $id")
  [[ $reader =~ ^[0-9]+$ ]] || { echo "  FAIL no reader is there"; exit 1; }
}
held ""
is "it is bounded" "$(awk '/Max cpu time|Max data size|Max core file/ {print $(NF - 1)}' "/proc/$reader/limits" | sort | xargs)" "0 10 536870912"
kill -KILL "$reader"
wait "$refreshing"
is "one that ends before its account is read: that is said, and the next account is read" "$(jq -c '[.changed, [.accounts[].state]]' "$t/held") $(titles 2)" \
  '[true,["ok","unreadable","ok"]] Stand-up,Stand-up,Mine,Last moved,Dinner'
touch "$t/one/release"
rm -f "$t/one/log"
is "it is not tried again every half hour" "$(agenda refresh | jq -r '.accounts[1].state') $(cat "$t/one/log" 2>/dev/null)" "unreadable "
is "but when a person asks" "$(agenda refresh --asked "$id" | jq -r '.accounts[1].state')" ok
held ""
kill -KILL "$(ps -o ppid= -p "$reader" | xargs)"
wait "$refreshing" 2>/dev/null
sleep 0.2
is "it ends with the one that waits for it" "$(pgrep -f "refresh-one $id")" ""
# A new password is being tried; the old one is refused meanwhile, and tried once more before the new one is kept.
jq --arg i "$id" '.[$i] = "old"' "$vault" >"$t/x" && cat "$t/x" >"$vault"
rm -f "$t/one"/release* "$t/one/log"
echo hold >"$t/one/mode"
agenda add <<<"{\"id\":\"$id\",\"password\":\"right\"}" >"$t/new" &
new=$!
asked_for "$t/one/log"
: >"$t/one/mode"
is "the old password" "$(agenda refresh --asked "$id" | jq -r '.accounts[1].state')" refused
held 2 --asked "$id"
: >"$t/one/mode"
touch "$t/one/release"
wait "$new"
touch "$t/one/release2"
wait "$refreshing"
is "the answer to it does not count once there is a new one" "$(jq -r .account.state "$t/new") $(jq -r '.accounts[1].state' "$t/held") $(state state 1)" "ok ok ok"

echo "saving"
event "$t/last.ics" z "Last, not saved" "$(day tomorrow)T130000Z"
is "when nothing can be written, that is said" "$(trap '' XFSZ; ulimit -f 0; agenda refresh | jq -c '[.ok, .why, .changed]')" '[false,"disk",false]'
is "the events stay, and are read the next time" "$(titles 2 | grep -c "Last moved") $(agenda refresh | jq -c '[.ok, .changed]') $(titles 2 | grep -c "not saved")" '1 [null,true] 1'
echo long >"$t/one/mode"
is "a server that says too much of itself" "$(agenda add <<<"{\"id\":\"$id\",\"password\":\"right\"}" | jq -r .account.state) $(($(stat -c %s "$home/agenda/accounts.json") < 20000))" "ok 1"
: >"$t/one/mode"

echo "an account has its size"
for n in 1 2 3 4; do
  for i in $(seq 90); do printf 'BEGIN:VEVENT\r\nUID:%s-%s\r\nDTSTART:%sT100000Z\r\nSUMMARY:%060000d\r\nEND:VEVENT\r\n' "$n" "$i" "$(day tomorrow)" 0; done >"$t/x"
  { printf 'BEGIN:VCALENDAR\r\n'; cat "$t/x"; printf 'END:VCALENDAR\r\n'; } >"$c/work/big$n.ics"
done
echo 9 >"$c/work/ctag"
is "what does not fit is left out" "$(agenda refresh "$id" | jq -r '.accounts[1].state') $(($(du -sb "$home/agenda" | cut -f1) < 20 * 1024 * 1024))" "ok 1"
is "that is said, and the rest is there" "$(agenda events --from "$(date +%F)" --days 2 | jq -c --arg i "$id" '[.partial == [$i], ([.events[].title] | index("Dinner") != null)]')" "[true,true]"
home=$t/state vault=$t/vault.json

echo "what is kept is damaged"
echo "{" >"$t/state/agenda/accounts.json"
is "no account is invented" "$(agenda accounts)" '{"accounts":[]}'
event "$t/g.ics" z New "$(day tomorrow)T200000Z"
is "the next change puts it aside" "$(add file "$t/g.ics" | jq .ok) $(find "$t/state/agenda" -name "*damaged*" | wc -l)" "true 1"
is "no word of any of it was written elsewhere" "$(cat "$t/said")" ""
wait "$names"
is "a reader stops at the time it may take: the next account is read" "$(cat "$t/names/answer")" '[true,["unreadable","ok"]] After'
wait "$slow"
is "a server that never ends is left" "$(cat "$t/slow/answer")" "unreachable 1"
is "wrong questions" "$(agenda events --from today --days 3; echo $?) $(agenda events --from 2026-12-30 --days 63; echo $?) $(agenda; echo $?)" "2 2 2"

((fails == 0)) && echo "PASS agenda" || echo "FAIL agenda: $fails"
exit $((fails > 0))
