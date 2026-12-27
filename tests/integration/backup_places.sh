#!/usr/bin/env bash
# grassfield-backup with the places that go through rclone (ADR-0104 section 8; docs/specs/backup.md, "Tests"): a shared folder of a real
# Samba, a real WebDAV server (rclone's own) with a password and a certificate, a cloud of the person's own rclone. For each: set-up,
# the refusals (password, address, share, certificate, no encryption), a backup, a copy, a file's versions, a full restore on another
# computer, a server gone in the middle and back, a place without room; then what is kept when everything is. The passwords are looked for
# in the arguments of every process, in backup.json, in the progress and in what the program says.
# Nothing real is touched: a development process with its own HOME and a test Vault (ADR-0019), servers on ports of 127.0.0.1. SKIP without
# restic, rclone or Samba. The part without room needs a small file system: GRASSFIELD_TEST_SMALL, a folder of 30 to 80 MB.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root" || exit 1
for tool in restic rclone smbd pdbedit jq openssl curl python3; do
  command -v "$tool" >/dev/null || { echo "SKIP backup_places: $tool is not installed"; exit 0; }
done
[[ -n ${GRASSFIELD_BACKUP_BIN:-} ]] || apps/backup/build-direct.sh >/dev/null || { echo "FAIL backup_places: build"; exit 1; }
bin=${GRASSFIELD_BACKUP_BIN:-$root/.dev/build/grassfield-backup}
restic=$(command -v restic)
rclone=$(command -v rclone)

t=$(mktemp -d)
servers=()
# shellcheck disable=SC2329 # run by the trap
finish() {
  for pid in "${servers[@]}"; do kill "$pid" 2>/dev/null; done
  wait 2>/dev/null
  chmod -R u+rwx "$t" 2>/dev/null
  rm -rf "$t"
}
trap finish EXIT
# shellcheck source=tests/integration/backup-lib.sh
. tests/integration/backup-lib.sh

password='pass word-é$x'
gb() {
  env -i PATH="$PATH" HOME="$home" XDG_RUNTIME_DIR="$c/run" LANG=C.UTF-8 GRASSFIELD_DEV=1 GRASSFIELD_LANG=en SSL_CERT_FILE="${certificates:-$t/ca.pem}" \
    GRASSFIELD_BACKUP_VAULT="$c/vault.json" GRASSFIELD_BACKUP_RESTIC="$t/restic" GRASSFIELD_BACKUP_RCLONE="$t/rclone" \
    GRASSFIELD_BACKUP_MACHINE_ID="$c/machine-id" GRASSFIELD_POWER_SUPPLY="$c/power" "$bin" "$@" 2>>"$t/said"
}
port() { python3 -I -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])'; }
answers() { for _ in $(seq 100); do (exec 3<>"/dev/tcp/127.0.0.1/$1") 2>/dev/null && return 0; sleep 0.1; done; return 1; }

# Every argument that restic and rclone get is written down: no secret may be in it.
for tool in restic rclone; do
  printf '#!/bin/bash\nprintf "%%s\\n" "$@" >>%q\n' "$t/arguments" >"$t/$tool"
  # What $t/late does comes right after a plain "unlock".
  [[ $tool == rclone ]] || printf 'if [[ -e %q && " $* " == *" unlock "* && " $* " != *" --remove-all "* ]]; then %q "$@"; r=$?; bash %q; exit "$r"; fi\n' "$t/late" "$restic" "$t/late" >>"$t/$tool"
  printf 'exec %q "$@"\n' "${!tool}" >>"$t/$tool"
  chmod 700 "$t/$tool"
done

mkdir -p "$t/share" "$t/dav" "$t/smb"/{private,lock,state,cache,pid,rpc}
[[ -z ${GRASSFIELD_TEST_SMALL:-} ]] || mkdir -p "$GRASSFIELD_TEST_SMALL/share" "$GRASSFIELD_TEST_SMALL/dav"
small=${GRASSFIELD_TEST_SMALL:-$t/share}
smb_port=$(port)
cat >"$t/smb/smb.conf" <<CONF
[global]
  smb ports = $smb_port
  bind interfaces only = yes
  interfaces = 127.0.0.1
  private dir = $t/smb/private
  lock directory = $t/smb/lock
  state directory = $t/smb/state
  cache directory = $t/smb/cache
  pid directory = $t/smb/pid
  ncalrpc dir = $t/smb/rpc
  log file = $t/smb/log
  server min protocol = SMB2
  security = user
  disable spoolss = yes
  load printers = no
[Partagé]
  path = $t/share
  read only = no
[small]
  path = $small
  read only = no
[locked]
  path = $t/share
  read only = yes
CONF
user=$(id -un)
printf '%s\n%s\n' "$password" "$password" | pdbedit -s "$t/smb/smb.conf" -t -a -u "$user" >"$t/smb/passwd.log" 2>&1 || { echo "SKIP backup_places: this Samba makes no account here"; exit 0; }
samba() { # in a group of its own: it ends its whole group
  setsid smbd -s "$t/smb/smb.conf" --foreground --no-process-group --debug-stdout >"$t/smb/out" 2>&1 &
  servers+=($!)
  samba_pid=$!
  answers "$smb_port"
}
samba || { echo "SKIP backup_places: Samba does not start here"; tail -3 "$t/smb/out"; exit 0; }

# A certificate of our own authority for 127.0.0.1.
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=Test" -addext "subjectAltName=IP:127.0.0.1" -keyout "$t/tls.key" -out "$t/ca.pem" 2>/dev/null
dav_port=$(port) plain_port=$(port) full_port=$(port)
dav() { # port, folder, [certificate]
  local tls=()
  [[ -z ${3:-} ]] || tls=(--cert "$t/ca.pem" --key "$t/tls.key")
  RCLONE_CONFIG=/dev/null RCLONE_USER=ada RCLONE_PASS="$password" "$rclone" serve webdav "$2" --addr "127.0.0.1:$1" "${tls[@]}" >>"$t/dav.log" 2>&1 &
  servers+=($!)
  dav_pid=$!
  answers "$1"
}
# rclone's own server says "405" for a write that its disk had no room for. The standard (RFC 4918, 11.5) and Nextcloud say "507": this front
# passes everything on, and says it.
front() { # port, port behind
  python3 -I - "$1" "$2" "$t/ca.pem" "$t/tls.key" >>"$t/front.log" 2>&1 <<'PY' &
import http.client, http.server, ssl, sys
class Front(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def pass_on(self):
        body = b""
        if self.headers.get("Transfer-Encoding") == "chunked":
            while size := int(self.rfile.readline(), 16):
                body += self.rfile.read(size)
                self.rfile.readline()
            self.rfile.readline()
        else:
            body = self.rfile.read(int(self.headers.get("Content-Length") or 0))
        behind = http.client.HTTPConnection("127.0.0.1", int(sys.argv[2]))
        kept = {k: v for k, v in self.headers.items() if k.lower() not in ("transfer-encoding", "content-length", "connection", "accept-encoding")}
        if "Destination" in kept:
            kept["Destination"] = kept["Destination"].replace("https://", "http://").replace(":" + sys.argv[1], ":" + sys.argv[2])
        behind.request(self.command, self.path, body, kept)
        answer = behind.getresponse()
        data = answer.read()
        full = self.command == "PUT" and answer.status == 405
        self.send_response(507 if full else answer.status, "Insufficient Storage" if full else answer.reason)
        for k, v in answer.getheaders():
            if k.lower() not in ("transfer-encoding", "content-length", "connection"):
                self.send_header(k, v)
        self.send_header("Content-Length", answer.getheader("Content-Length", "0") if self.command == "HEAD" else str(len(data)))
        self.end_headers()
        self.wfile.write(data)
        behind.close()
    do_GET = do_HEAD = do_PUT = do_DELETE = do_OPTIONS = do_PROPFIND = do_MKCOL = do_MOVE = do_COPY = do_PROPPATCH = pass_on
server = http.server.ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), Front)
tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
tls.load_cert_chain(sys.argv[3], sys.argv[4])
server.socket = tls.wrap_socket(server.socket, server_side=True)
server.serve_forever()
PY
  servers+=($!)
  answers "$1"
}
dav "$plain_port" "$t/dav"
dav "$dav_port" "$t/dav" tls || fail "the WebDAV server starts"

smb() { jq -nc --arg h "${1:-smb://127.0.0.1:$smb_port/Partagé}" --arg u "$user" --arg p "${2-$password}" --arg f "${3:-}" '{kind:"smb",host:$h,user:$u,password:$p,folder:$f,name:"NAS"}'; }
web() { jq -nc --arg e "${1:-https://127.0.0.1:$dav_port}" --arg p "${2-$password}" --arg f "${3:-}" '{kind:"webdav",endpoint:$e,user:"ada",password:$p,folder:$f,name:"Web"}'; }
reason() { gb setup <<<"$1" | jq -r '.reason // "ok"'; }

computer one
mkdir -p "$home/Documents/Sub"
echo one >"$home/Documents/report.txt"
ln -s report.txt "$home/Documents/link"
head -c 3M /dev/urandom >"$home/Documents/picture"

echo "refusals"
is "a wrong password (SMB)" "$(reason "$(smb "" wrong)")" login
is "a wrong password (WebDAV)" "$(reason "$(web "" wrong)")" login
is "no such shared folder" "$(reason "$(smb "smb://127.0.0.1:$smb_port/nowhere")")" share
is "a shared folder that is read only" "$(reason "$(smb "smb://127.0.0.1:$smb_port/locked")")" readonly
is "nobody answers (SMB)" "$(reason "$(smb "smb://127.0.0.1:$(port)/Partagé")")" offline
is "nobody answers (WebDAV)" "$(reason "$(web "https://127.0.0.1:$(port)")")" offline
is "a certificate nobody vouches for" "$(certificates=/etc/ssl/certs/ca-certificates.crt reason "$(web)")" certificate
is "no encryption: refused until it is accepted" "$(reason "$(web "http://127.0.0.1:$plain_port")")" plain
is "a place without backups" "$(reason "$(web | jq -c '.connect = true')")" none
is "nothing is kept of the refusals" "$(json '.destinations | length' 2>/dev/null || echo 0) $(jq length "$c/vault.json" 2>/dev/null || echo 0)" "0 0"

echo "shared folder and WebDAV"
a=$(gb setup <<<"$(smb)")
is "a shared folder is set up" "$(jq -r .ok <<<"$a")" true
nas=$(jq -r .id <<<"$a")
is "the same twice is refused" "$(reason "$(smb)")" already
is "another folder of it is another place" "$(reason "$(smb "" "$password" other)")" ok
gb remove "$(json '.destinations[1].id')" >/dev/null
a=$(gb setup <<<"$(web)")
web=$(jq -r .id <<<"$a")
is "a WebDAV server is set up with the same key" "$(jq -r .ok <<<"$a") $(jq -r --arg a "$nas" --arg b "$web" '(.[$a] | fromjson | .key) == (.[$b] | fromjson | .key)' "$c/vault.json")" "true true"
gb sheet "$t/sheet.txt" >/dev/null
gb run --scheduled
is "each server is backed up to" "$(json '[.destinations[] | "\(.lastResult) \(.backups)"] | join(", ")')" "ok 1, ok 1"
echo "two!" >"$home/Documents/report.txt"
mkdir -p "$t/disk"
disk=$(gb setup <<<"{\"kind\":\"folder\",\"path\":\"$t/disk\",\"name\":\"Disk\"}" | jq -r .id)
gb run --scheduled
is "with a disk, the servers get a copy" "$(json '[.destinations[] | "\(.lastResult) \(.backups)"] | join(", ")')" "ok 2, ok 2, ok 1"
v=$(gb versions "$home/Documents/report.txt")
is "a file's versions, in the three places" "$(jq -c '[.versions[].size]' <<<"$v") $(jq '.versions[0].places | length' <<<"$v")" "[5,4] 3"
old=$(jq -c --arg d "$nas" '.versions[1].places[] | select(.destination == $d)' <<<"$v")
is "an old version comes from the shared folder" "$(cat "$(gb fetch "$nas" "$(jq -r .snapshot <<<"$old")" "$(jq -r .path <<<"$old")" | jq -r .file)")" one

echo "a server gone"
last=$(json '.destinations[0].lastSuccess')
kill "$samba_pid"; wait "$samba_pid" 2>/dev/null
echo "three" >"$home/Documents/report.txt"
start=$SECONDS
gb run --scheduled
is "the shared folder is away, the others get the backup" "$(json '[.destinations[].lastResult] | join(" ")')" "offline ok ok"
ok "and it is told in time ($((SECONDS - start)) s)" test $((SECONDS - start)) -lt 60
is "its last backup stays what it was" "$(json '.destinations[0].lastSuccess')" "$last"
samba
gb run --scheduled
# Its own first one, and the three of the disk: the missed one with the new one.
is "it is back: it receives what it missed" "$(json '.destinations[0] | "\(.lastResult) \(.backups)"')" "ok 4"
is "nothing is missing from it" "$(gb snapshots "$nas" | jq -c '[.snapshots[].time]' | cut -d, -f1-3)" "$(gb snapshots "$disk" | jq -c '[.snapshots[].time]' | tr -d ']')"
# In the middle of a backup: the server ends and comes back in time (it has five minutes), so the same backup goes on.
gb remove "$disk" >/dev/null
gb remove "$nas" >/dev/null
head -c 150M /dev/urandom >"$home/Documents/film"
gb run --scheduled &
run=$!
for _ in $(seq 500); do [[ $(du -sm "$t/dav" | cut -f1) -gt 20 ]] && break; sleep 0.02; done
kill "$dav_pid"; wait "$dav_pid" 2>/dev/null
gone=$(du -sm "$t/dav" | cut -f1)
sleep 3
ok "the server ended before the backup did ($gone MB of 150)" kill -0 "$run"
dav "$dav_port" "$t/dav" tls
wait "$run"
is "a server that comes back during a backup: it goes through" "$(json '.destinations[0].lastResult')" ok
# "Stop" while it is away: restic would go on trying to take its lock back.
head -c 150M /dev/urandom >"$home/Documents/film"
had=$(du -sm "$t/dav" | cut -f1)
gb run --scheduled &
run=$!
for _ in $(seq 500); do [[ $(du -sm "$t/dav" | cut -f1) -gt $((had + 20)) ]] && break; sleep 0.02; done
kill "$dav_pid"; wait "$dav_pid" 2>/dev/null
sleep 2
start=$SECONDS
pkill -P "$run"; wait "$run"
ok "it stops when it is asked to, without the server ($((SECONDS - start)) s)" test $((SECONDS - start)) -lt 28
is "and says so" "$(json '.destinations[0].lastResult') $(gb state | jq -r .running)" "stopped false"
dav "$dav_port" "$t/dav" tls
gb run --scheduled
is "the next backup goes through, the lock left behind or not" "$(json '.destinations[0].lastResult')" ok
key=$(jq -r --arg i "$web" '.[$i] | fromjson | .key' "$c/vault.json")
# The lock of the stopped one is still there: nobody took it away.
ok "and the repository is whole" env RESTIC_PASSWORD="$key" "$restic" -q -r "$t/dav/grassfield-backups" check --no-lock --read-data
rm "$home/Documents/film"

echo "a cloud of the person's own rclone"
is "no settings: no cloud" "$(gb clouds | jq -c .clouds)" "[]"
mkdir -p "$home/.config/rclone" "$t/cloud"
printf '[My cloud]\ntype = alias\nremote = %s\n\n[grassfield]\ntype = alias\nremote = /nowhere\n' "$t/cloud" >"$home/.config/rclone/rclone.conf"
chmod 600 "$home/.config/rclone/rclone.conf"
is "its clouds are listed" "$(gb clouds | jq -c '[.clouds[].name]')" '["My cloud","grassfield"]'
cloud=$(gb setup <<<'{"kind":"rclone","remote":"My cloud","folder":"deep/er"}' | jq -r .id)
gb run --scheduled
is "it is set up and gets a backup" "$(json '.destinations[1] | "\(.name) \(.lastResult) \(.backups)"') $(ls "$t/cloud/deep/er/config" 2>/dev/null | wc -l)" "My cloud ok 1 1"
is "a cloud that is not there" "$(reason '{"kind":"rclone","remote":"gone"}')" cloud
is "a name that is an option" "$(reason '{"kind":"rclone","remote":"--config=/tmp/x"}')" cloud
is "a name that makes a cloud on the spot" "$(reason '{"kind":"rclone","remote":":local"}')" cloud
RCLONE_CONFIG_PASS=x "$rclone" --config "$home/.config/rclone/rclone.conf" config encryption set --password-command "echo x" >/dev/null 2>&1
if head -3 "$home/.config/rclone/rclone.conf" | grep -q ENCRYPT; then
  is "settings behind a password are told" "$(gb clouds | jq -r .reason)" locked
  gb run --scheduled
  is "and so does the backup" "$(json '.destinations[1].lastResult')" locked
fi
gb remove "$cloud" >/dev/null

echo "another computer"
computer two
a=$(gb setup <<<"$(web | jq -c --arg s "$t/sheet.txt" '. + {connect: true, sheet: $s}')")
is "the server and the sheet are enough" "$(jq -r '"\(.ok) \(.existing)"' <<<"$a")" "true true"
is "a wrong key is told" "$(reason "$(smb | jq -c '. + {connect: true, key: "WRONG"}')")" key
first=$(gb snapshots "$(jq -r .id <<<"$a")" | jq -r '.snapshots[-1].id')
want "$(jq -r .id <<<"$a")" "$first" new '[]' >/dev/null
gb run-restore
new=$(json .lastRestore.folder)
is "everything is back" "$(cat "$new/Documents/report.txt") $(readlink "$new/Documents/link") $(stat -c %s "$new/Documents/picture")" "one report.txt 3145728"

# restic's plain "unlock" leaves a lock that it cannot read, and its other way takes all of them.
state() { jq "$1" "$home/.local/state/grassfield/backup.json" >"$c/x" && cat "$c/x" >"$home/.local/state/grassfield/backup.json"; }
for place in smb web; do
  echo "a damaged lock on a server ($place)"
  computer "lock-$place"
  mkdir -p "$home/Documents"
  echo one >"$home/Documents/report.txt"
  is "it is set up" "$(reason "$($place "" "$password" locks)")" ok
  gb sheet "$c/sheet.txt" >/dev/null
  gb run --scheduled
  is "and works" "$(json '.destinations[0].lastResult')" ok
  on=$t/share/locks/locks
  [[ $place == smb ]] || on=$t/dav/locks/locks
  leave() { # name: a lock that a server lost a part of (through the server: rclone's own remembers what a folder holds)
    head -c 180 /dev/urandom >"$c/damaged"
    if [[ $place == smb ]]; then cp "$c/damaged" "$on/$1"; else curl -sf --noproxy '*' --cacert "$t/ca.pem" -u "ada:$password" -T "$c/damaged" "https://127.0.0.1:$dav_port/locks/locks/$1"; fi
  }
  held() { find "$on" -type f | wc -l; }
  leave "$(printf %064d 1)"
  is "it is left there" "$(held)" 1
  gb run --scheduled
  is "seen for the first time, it stays" "$(json '.destinations[0].lastResult') $(held)" "busy 1"
  state 'del(.destinations[0].undatedSince)' # half an hour has gone
  # Another computer starts between the look at the locks and their removal.
  : >"$t/arguments"
  leave_late=$(declare -f leave)
  printf 'place=%q on=%q c=%q t=%q password=%q dav_port=%q\n%s\nleave %064d\n' "$place" "$on" "$c" "$t" "$password" "$dav_port" "$leave_late" 2 >"$t/late"
  gb run --scheduled
  mv "$t/late" "$t/was-late"
  is "one that was made since: neither goes" "$(held) $(grep -c -- --remove-all "$t/arguments")" "2 0"
  state 'del(.destinations[0].unlocked, .destinations[0].barred)'
  gb run --scheduled
  is "the two are seen together for the first time" "$(json '.destinations[0].lastResult') $(held)" "busy 2"
  state 'del(.destinations[0].undatedSince)'
  gb run --scheduled
  is "half an hour later both go" "$(json '.destinations[0].lastResult') $(held)" "busy 0"
  gb run --scheduled
  is "no backup just after" "$(json '.destinations[0].lastResult')" busy
  state 'del(.destinations[0].unlocked, .destinations[0].barred)' # ten minutes have gone
  gb run --scheduled
  is "ten minutes later, the backups work again" "$(json '.destinations[0] | "\(.lastResult) \(.backups)"')" "ok 2"
  # An empty one, left by an upload that ended too soon: restic passes it, so it stays, and nothing is taken away from the others for it.
  if [[ $place == smb ]]; then : >"$on/$(printf %064d 3)"; else curl -sf --noproxy '*' --cacert "$t/ca.pem" -u "ada:$password" -T /dev/null "https://127.0.0.1:$dav_port/locks/locks/$(printf %064d 3)"; fi
  state '.destinations[0].lastPrune = 1'
  gb run --scheduled
  is "an empty lock, seen for the first time: the backup is made, nothing is removed" "$(json '.destinations[0] | "\(.lastResult) \(.lastPrune)"') $(held)" "ok 1 1"
  state 'del(.destinations[0].undatedSince)'
  : >"$t/arguments"
  gb run --scheduled
  is "half an hour later the place is tidied, and the lock stays" "$(json '.destinations[0] | "\(.lastResult) \(.lastPrune > 1)"') $(held) $(grep -c -- --remove-all "$t/arguments")" "ok true 1 0"
done

if [[ -n ${GRASSFIELD_TEST_SMALL:-} ]]; then
  for place in smb webdav; do
    echo "a place without room ($place)"
    computer "small-$place"
    mkdir -p "$home/Documents"
    if [[ $place == smb ]]; then
      request=$(smb "smb://127.0.0.1:$smb_port/small/share")
    else
      behind=$(port)
      dav "$behind" "$GRASSFIELD_TEST_SMALL/dav"
      front "$full_port" "$behind"
      request=$(web "https://127.0.0.1:$full_port")
    fi
    echo first >"$home/Documents/notes"
    is "it is set up" "$(reason "$request")" ok
    gb sheet "$c/sheet.txt" >/dev/null
    gb run --scheduled
    is "a first backup fits" "$(json '.destinations[0] | "\(.lastResult) \(.backups)"')" "ok 1"
    head -c 200M /dev/urandom >"$home/Documents/large"
    start=$SECONDS
    gb run --scheduled
    is "one that never fits: said so" "$(json '.destinations[0].lastResult')" full
    ok "without a quarter of an hour of tries ($((SECONDS - start)) s)" test $((SECONDS - start)) -lt 90
    is "and the backup that is there stays" "$(gb snapshots "$(json '.destinations[0].id')" | jq '.snapshots | length')" 1
    rm "$home/Documents/large"
    rm -rf "${GRASSFIELD_TEST_SMALL:?}"/{share,dav}/*
  done

  # Everything is kept until the space runs out: then the oldest go, and only when that can be enough.
  echo "everything, until the space runs out"
  computer all
  mkdir -p "$home/Documents" "$GRASSFIELD_TEST_SMALL/disk"
  gb setup <<<"{\"kind\":\"folder\",\"path\":\"$GRASSFIELD_TEST_SMALL/disk\",\"name\":\"Small\"}" >/dev/null
  gb sheet "$c/sheet.txt" >/dev/null
  gb set <<<'{"keep":"all"}' >/dev/null
  is "it is chosen" "$(gb state | jq -r .keep)" all
  size=$(($(stat -f -c '%a * %S / 1024' "$GRASSFIELD_TEST_SMALL")))
  results=
  for i in 1 2 3 4 5 6 7 8; do
    head -c $((size / 5))K /dev/urandom >"$home/Documents/photo"
    echo "$i" >"$home/Documents/number"
    gb run --scheduled
    results+=$(json '.destinations[0].lastResult')' '
  done
  is "eight backups of a fifth of the disk each all work" "$results" "ok ok ok ok ok ok ok ok "
  id=$(json '.destinations[0].id')
  left=$(gb snapshots "$id" | jq '.snapshots | length')
  ok "the oldest made room for them ($left are left)" test "$left" -ge 2 -a "$left" -lt 8
  is "the newest is there" "$(gb versions "$home/Documents/number" | jq -r '.versions[0].size')" 2
  head -c $((size * 2))K /dev/urandom >"$home/Documents/photo"
  gb run --scheduled
  is "a file larger than the disk: full, and no backup is given up for it" "$(json '.destinations[0].lastResult') $(gb snapshots "$id" | jq '.snapshots | length')" "full $left"
  rm -rf "${GRASSFIELD_TEST_SMALL:?}/disk"

  # A file that would fit on the disk, but not beside what the newest backup holds. The size of the older ones says they make the room; they
  # do not, since restic keeps what it wrote together for as long as a backup needs a part of it.
  echo "a history that cannot make the room"
  computer kept
  mkdir -p "$home/Documents" "$GRASSFIELD_TEST_SMALL/disk"
  gb setup <<<"{\"kind\":\"folder\",\"path\":\"$GRASSFIELD_TEST_SMALL/disk\",\"name\":\"Small\"}" >/dev/null
  gb sheet "$c/sheet.txt" >/dev/null
  gb set <<<'{"keep":"all"}' >/dev/null
  id=$(json '.destinations[0].id')
  for i in $(seq 30); do head -c $((size / 100))K /dev/urandom >"$home/Documents/$i"; done
  gb run --scheduled
  for i in $(seq 1 2 30); do head -c $((size / 100))K /dev/urandom >"$home/Documents/$i"; done
  gb run --scheduled
  for i in 1 2 3 4; do
    echo "$i" >"$home/Documents/number"
    gb run --scheduled
  done
  is "six backups" "$(json '.destinations[0] | "\(.lastResult) \(.backups)"')" "ok 6"
  head -c $((size * 62 / 100))K /dev/urandom >"$home/Documents/film"
  results=
  for i in 1 2; do
    gb run --scheduled
    results+="$(json '.destinations[0].lastResult') $(gb snapshots "$id" | jq '.snapshots | length') "
  done
  is "full, and none of them is given up for nothing" "$results" "full 6 full 6 "
  : >"$home/Documents/film"
  gb run --scheduled
  is "without it the backups go on" "$(json '.destinations[0] | "\(.lastResult) \(.backups)"')" "ok 7"
  rm -rf "${GRASSFIELD_TEST_SMALL:?}/disk"

  echo "everything, until the space runs out on a server"
  computer far
  mkdir -p "$home/Documents"
  is "it is set up" "$(reason "$(smb "smb://127.0.0.1:$smb_port/small/share")")" ok
  gb sheet "$c/sheet.txt" >/dev/null
  gb set <<<'{"keep":"all"}' >/dev/null
  results=
  for i in 1 2 3 4; do
    head -c $((size * 3 / 10))K /dev/urandom >"$home/Documents/photo"
    gb run --scheduled
    results+=$(json '.destinations[0].lastResult')' '
  done
  left=$(gb snapshots "$(json '.destinations[0].id')" | jq '.snapshots | length')
  is "four backups of three tenths of it each all work" "$results" "ok ok ok ok "
  ok "the oldest made room for the last ($left are left)" test "$left" -ge 1 -a "$left" -lt 4
  rm -rf "${GRASSFIELD_TEST_SMALL:?}"/{share,dav,disk}
else
  echo "  SKIP a place without room: GRASSFIELD_TEST_SMALL is not a small file system"
fi

echo "secrets"
obscured=$(printf '%s\n' "$password" | RCLONE_CONFIG=/dev/null "$rclone" obscure -)
ok "the password reaches rclone as it was typed" test "$(RCLONE_CONFIG=/dev/null "$rclone" reveal "$obscured")" = "$password"
ok "no password or key in an argument" bash -c '! grep -qF -e "$2" -e "$3" "$1"' _ "$t/arguments" "$password" "$key"
ok "no account of a server in one either" bash -c '! grep -q "RCLONE_CONFIG\|pass=" "$1"' _ "$t/arguments"
ok "restic starts rclone with its own arguments only" bash -c 'grep -qx "rclone.program=.*/rclone" "$1" && ! grep -q "^rclone.args" "$1"' _ "$t/arguments"
ok "no password in a file but the test's Vault" bash -c '! grep -rlF --exclude=vault.json "$2" "$1"/one/home/.local "$1"/one/run "$1"/two "$1"/said' _ "$t" "$password"

echo
if ((fails)); then
  echo "FAIL backup_places: $fails failed"
  sort "$t/said" | uniq -c | tail -20
  exit 1
fi
echo "PASS backup_places"
