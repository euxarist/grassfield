#!/usr/bin/env bash
# The index of documents (localsearch, optional; ADR-0027 amendment 4): its start leaves the reader of contents out on battery, in the
# Grassfield session only; a change of the power source starts it again only when it should run otherwise; the shell tells it so. The bus, the
# user manager and the indexer are stand-ins, but for the last part: the real localsearch, where it is installed, finds a document by what it
# holds with the arguments Files and Search use, on battery too for what it has read before. Nothing touches the session or its index.
# Prints PASS/FAIL, exits non-zero on failure.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
cd "$root" || exit 1
mkdir -p "$root/.dev"
tmp=$(mktemp -d "$root/.dev/document-index.XXXXXX")
pids=()
trap 'kill "${pids[@]}" 2>/dev/null; wait 2>/dev/null; rm -rf "$tmp"' EXIT
fails=0
check() { if [[ $2 == "$3" ]]; then echo "PASS document-index: $1"; else echo "FAIL document-index: $1: \"$2\", not \"$3\""; fails=1; fi; }
program=$root/packaging/bin/grassfield-document-index
mkdir -p "$tmp/bin"
# shellcheck disable=SC2016  # the stand-ins expand their own arguments
{
  printf '#!/bin/sh\ncat "%s/battery" 2>/dev/null || exit 1\n' "$tmp" >"$tmp/bin/busctl"
  printf '#!/bin/sh\ncase $* in *MainPID*) cat "%s/pid" ;; *) echo "$*" >>"%s/asked" ;; esac\n' "$tmp" "$tmp" >"$tmp/bin/systemctl"
  printf '#!/bin/sh\n[ "$1" = --help ] && { echo "  -x, --no-extractor"; exit; }\necho "started $*"\n' >"$tmp/bin/indexer"
  printf '#!/bin/sh\n[ "$1" = --help ] && { echo "  -h, --help"; exit; }\necho "started $*"\n' >"$tmp/bin/older"
}
chmod +x "$tmp"/bin/*
start() { env -u GRASSFIELD_SESSION PATH="$tmp/bin:$PATH" "${@:2}" "$program" "$tmp/bin/$1"; }

echo "b true" >"$tmp/battery"
check "on battery, contents are not read" "$(start indexer GRASSFIELD_SESSION=1)" "started --no-extractor"
check "outside the Grassfield session nothing changes" "$(start indexer)" "started "
check "a localsearch without the option still starts" "$(start older GRASSFIELD_SESSION=1)" "started "
echo "b false" >"$tmp/battery"
check "on the adapter they are" "$(start indexer GRASSFIELD_SESSION=1)" "started "
rm "$tmp/battery"
check "and on a computer without UPower" "$(start indexer GRASSFIELD_SESSION=1)" "started "

changed() { : >"$tmp/asked"; PATH="$tmp/bin:$PATH" "$program" --power; cat "$tmp/asked"; }
again="--user --no-block try-restart localsearch-3.service"
sleep 120 & pids+=($!); reads=$!
python3 -I -c 'import time; time.sleep(120)' --no-extractor & pids+=($!); leaves=$!
sleep 0.3
for case in "true $reads:$again" "true $leaves:" "false $leaves:$again" "false $reads:" "true 0:"; do
  read -r source pid <<<"${case%%:*}"
  echo "b $source" >"$tmp/battery"; echo "$pid" >"$tmp/pid"
  case $pid in 0) runs="no index" ;; "$leaves") runs="contents left out" ;; *) runs="contents read" ;; esac
  check "battery $source, $runs" "$(changed)" "${case#*:}"
done
drop=packaging/systemd/localsearch-3.service.d/10-grassfield.conf
check "the unit starts it that way" "$(grep '^ExecStart=' "$drop" | tr '\n' ' ')" "ExecStart= ExecStart=/usr/lib/grassfield/grassfield-document-index /usr/lib/localsearch-3 "

# --- the shell: UPower's stand-in on a bus of the test's own ---------------------------------------------------------------------------------
# It starts no program by itself: a search asked a moment too early would start an indexer of its own.
cat >"$tmp/bus.conf" <<XML
<busconfig><type>session</type><listen>unix:dir=$tmp</listen><auth>EXTERNAL</auth>
<policy context="default"><allow send_destination="*"/><allow receive_sender="*"/><allow own="*"/></policy></busconfig>
XML
bus() { dbus-daemon --config-file="$tmp/bus.conf" --fork --print-address=1 --print-pid=1 >"$1"; pids+=("$(tail -1 "$1")"); head -1 "$1"; }
if command -v qs >/dev/null && command -v dbus-daemon >/dev/null && python3 -c 'import gi' 2>/dev/null; then
  mkdir -p "$tmp"/{runtime,home,state,config,cfg}; chmod 700 "$tmp/runtime"
  for entry in shell/*; do [[ $entry == shell/shell.qml ]] || ln -s "$root/$entry" "$tmp/cfg/${entry#shell/}"; done
  cp tests/shell/document_index.d/power.qml "$tmp/cfg/shell.qml"
  printf '#!/bin/sh\n' >"$tmp/bin/omarchy-powerprofiles-set"; chmod +x "$tmp/bin/omarchy-powerprofiles-set"
  system=$(bus "$tmp/system"); session=$(bus "$tmp/session")
  echo 0 >"$tmp/on-battery"
  DBUS_SYSTEM_BUS_ADDRESS=$system python3 -I tests/fixtures/fake-power-source.py "$tmp/on-battery" & pids+=($!)
  sleep 0.5
  env -i PATH="$tmp/bin:$PATH" HOME="$tmp/home" XDG_RUNTIME_DIR="$tmp/runtime" GRASSFIELD_SESSION=1 GRASSFIELD_LANG=en GF_TOLD="$tmp/told" \
    GRASSFIELD_STATE_HOME="$tmp/state" GRASSFIELD_CONFIG_HOME="$tmp/config" DBUS_SYSTEM_BUS_ADDRESS="$system" DBUS_SESSION_BUS_ADDRESS="$session" \
    QT_QPA_PLATFORM=offscreen QML_IMPORT_PATH="$root/ui:$root/.dev/build/qml" timeout 60 qs -p "$tmp/cfg" --no-color >"$tmp/qs.log" 2>&1 & pids+=($!)
  for _ in {1..100}; do grep -q "document-index: ready" "$tmp/qs.log" && break; sleep 0.1; done
  sleep 1
  for source in 1 0 1; do echo $source >"$tmp/on-battery"; sleep 1; done # a plug that is moved
  check "the shell waits for the source to stay the same" "$(ls "$tmp/told" 2>/dev/null)" ""
  for _ in {1..200}; do [[ -e $tmp/told ]] && break; sleep 0.1; done
  check "then tells the index" "$(ls "$tmp/told" 2>/dev/null)" "$tmp/told"
  [[ -e $tmp/told ]] || tail -5 "$tmp/qs.log"
else
  echo "  SKIP the shell: qs, dbus-daemon or python-gobject is not installed"
fi

# --- the real localsearch -----------------------------------------------------------------------------------------------------------------------------------
if [[ -x /usr/lib/localsearch-3 ]] && command -v dconf >/dev/null; then
  # Not under /tmp: localsearch reads nothing there.
  home=$tmp/index; mkdir -p "$home/Documents" "$home/.config" "$tmp/run" "$tmp/db"; chmod 700 "$tmp/run"
  echo "XDG_DOCUMENTS_DIR=\"\$HOME/Documents\"" >"$home/.config/user-dirs.dirs"
  dconf compile "$tmp/db/gf" packaging/dconf/grassfield.d
  printf 'user-db:user\nfile-db:%s\n' "$tmp/db/gf" >"$tmp/profile"
  own=$(bus "$tmp/own")
  real=(env -i PATH="$PATH" HOME="$home" XDG_RUNTIME_DIR="$tmp/run" LANG=C.UTF-8 DCONF_PROFILE="$tmp/profile" DBUS_SESSION_BUS_ADDRESS="$own" DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent)
  # The arguments the two callers use.
  mapfile -t files < <(python3 -I - apps/files/src/filesearch.cpp <<'PY'
import re, sys
body = re.search(r"FileSearch::indexed\(.*?\n}", open(sys.argv[1], encoding="utf-8").read(), re.S).group(0)
print("\n".join(re.findall(r'QStringLiteral\("(-[a-z])"\)', body)))
PY
  )
  search=$(grep -oE '"localsearch", "search", .*KEEP' shell/search/find-files.py | grep -oE '"-[a-z]"' | tr -d '"' | tr '\n' ' ')
  found() { "${real[@]}" localsearch search "$@" 20 -- "$word" 2>/dev/null | grep -oE '[a-z]+\.txt' | sort -u | tr '\n' ' '; }
  until_found() { for _ in {1..50}; do [[ $("${real[@]}" localsearch search -l 20 -- "$word" 2>/dev/null) == *"$1"* ]] && return; sleep 0.2; done; }
  echo "a heron by the river" >"$home/Documents/letter.txt"
  "${real[@]}" /usr/lib/localsearch-3 >/dev/null 2>&1 & daemon=$!; pids+=("$daemon")
  word=heron; until_found letter
  check "Files finds a document by what it holds" "$(found "${files[@]}")" "letter.txt "
  # shellcheck disable=SC2086  # the arguments of find-files.py, one a word
  check "and Search" "$(found $search)" "letter.txt "
  kill "$daemon"; wait "$daemon" 2>/dev/null
  echo "an otter by the river" >"$home/Documents/later.txt"
  "${real[@]}" /usr/lib/localsearch-3 --no-extractor >/dev/null 2>&1 & daemon=$!; pids+=("$daemon")
  word=later; until_found later
  check "on battery, a new document has its name" "$(found -l)" "later.txt "
  sleep 1
  word=river
  check "and what was read before is still found" "$(found -l)" "letter.txt "
  kill "$daemon"; wait "$daemon" 2>/dev/null
  "${real[@]}" /usr/lib/localsearch-3 >/dev/null 2>&1 & daemon=$!; pids+=("$daemon")
  word=otter; until_found later
  check "back on the adapter, the new one is read" "$(found -l)" "later.txt "
else
  echo "  SKIP the real index: localsearch is not installed"
fi
exit $fails
