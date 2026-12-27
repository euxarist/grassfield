#!/usr/bin/env bash
# grassfield-connect with the real engine (KDE Connect's kdeconnectd) and a pretend phone, on a private bus (ADR-0103).
#
#   1  every plugin of the installed engine has a decision in bridges/connect/src/Policy.cpp
#   2  a device paired before Connect was turned on has the policy in its file before the engine starts
#   3  a phone asks: one notification, ours, without Accept; the code is in the state; the permissions are written; nothing is paired
#   4  the answer from the pane pairs it; only the open plugins are loaded; a refused kind of packet changes nothing; no file comes and no
#      page opens before the shell says that the session is unlocked, nor once it is locked again
#   5  a file arrives; its sender's "open it" is not obeyed; one notification; a page of the web opens in the person's browser
#   6  a permission closes and stays closed after both restart; ring reaches the phone; stopped, what needs an unlocked session is closed in
#      the engine's own file; Unpair
#   7  a pairing asked from here: accepted there, the device may do nothing until the answer here
#
# Where it runs, and what it starts: tests/integration/connect_engine.d/setup.sh. SKIPs (exit 0) elsewhere and without the engine.
set -uo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
name=connect_engine
# shellcheck source=tests/integration/connect_engine.d/setup.sh
source "$root/tests/integration/connect_engine.d/setup.sh"

# 1
check "every plugin of the engine is reviewed" "" "$(comm -3 <(find /usr/lib/qt6/plugins/kdeconnect -maxdepth 1 -name 'kdeconnect_*.so' -printf '%f\n' | sed 's/\.so$//' | sort) \
  <(grep -o 'kdeconnect_[a-z_]*' "$root/bridges/connect/src/Policy.cpp" | sort -u) | tr -d '\t' | tr '\n' ' ')"

# 2
old=0123456789abcdef0123456789abcdef
mkdir -p "$XDG_CONFIG_HOME/kdeconnect"
printf '[%s]\nname=Old phone\ntype=phone\n' "$old" >"$XDG_CONFIG_HOME/kdeconnect/trusted_devices"
start_connect || { echo "FAIL $name: the service does not start"; cat "$tmp/connect.log"; exit 1; }
check "the policy of a known device is written before the engine starts" "$open_at_pairing" "$(enabled "$old")"
check "without the engine, the state says so" false "$(state .engine)"
rm "$XDG_CONFIG_HOME/kdeconnect/trusted_devices"
# The person's browser.
mkdir -p "$XDG_DATA_HOME/applications"
printf '#!/bin/bash\necho "$# $*" >>%q\n' "$tmp/browsed" >"$tmp/browser"
chmod +x "$tmp/browser"
printf '[Desktop Entry]\nType=Application\nName=Browser\nExec=%s %%u\nMimeType=x-scheme-handler/http;x-scheme-handler/https;text/html;\n' "$tmp/browser" >"$XDG_DATA_HOME/applications/test-browser.desktop"
printf '[Default Applications]\nx-scheme-handler/http=test-browser.desktop\nx-scheme-handler/https=test-browser.desktop\ntext/html=test-browser.desktop\n' >"$XDG_CONFIG_HOME/mimeapps.list"
start_engine || { echo "FAIL $name: the engine does not start"; tail "$tmp/engine.log"; exit 1; }

# 3
self=$(engine "$K" org.kde.kdeconnect.daemon.selfId | tr -d "(',)")
start_phone 1 || { echo "FAIL $name: the phone cannot connect"; cat "$tmp/phone.log" "$tmp/engine.log"; exit 1; }
phone=$(sed -n 's/^connected //p' "$tmp/phone.log")
until_ok phone_is .pairing none
check "a device nearby is listed" "Test phone,phone,true" "$(state ".devices[] | select(.id == \"$phone\") | [.name, .kind, .reachable] | join(\",\")")"
echo pair >&7
until_ok phone_is .pairing asking
until_ok test -s "$tmp/notices"
sleep 0.5 # the engine's own question would come with ours
check "one question, ours, without an answer in it" "1|“Test phone” wants to connect|default" "$(jq -rs '"\(length)|\(.[0].title)|\(.[0].actions[0])"' "$tmp/notices")"
check "the code to compare is there" 8 "$(state ".devices[] | select(.id == \"$phone\") | .code | length")"
check "the permissions are written before the answer" "$open_at_pairing" "$(enabled "$phone")"
check "nothing is paired" false "$(engine "$K/devices/$phone" org.freedesktop.DBus.Properties.Get org.kde.kdeconnect.device isPaired | grep -o 'true\|false')"

# 4
check "the pane's answer" "()" "$(connect AnswerPairing "$phone" true)"
until_ok phone_is .pairing paired
check "it is paired" paired "$(state ".devices[] | select(.id == \"$phone\") | .pairing")"
echo "battery 64" >&7
until_ok phone_is .battery 64
check "its battery" 64 "$(state ".devices[] | select(.id == \"$phone\") | .battery")"
check "only the open plugins run" "$open_at_pairing" "$(loaded)"
echo 'file early.txt quiet' >&7
echo 'send kdeconnect.share.request {"url": "https://example.org/early"}' >&7
sleep 1
check "no file comes and no page opens before the session is unlocked" "no no" "$([[ -e $HOME/Downloads/early.txt ]] && echo yes || echo no) $([[ -e $tmp/browsed ]] && echo yes || echo no)"
start_shell 1
echo '{"type":"lock","locked":false}' >&6
until_ok loads "$open_unlocked"
check "files are open once it is" "$open_unlocked" "$(loaded)"
echo 'send kdeconnect.clipboard {"content": "from the phone"}' >&7
echo 'send kdeconnect.runcommand.request {"requestCommandList": true}' >&7
echo 'send kdeconnect.mousepad.request {"dx": 10, "dy": 10}' >&7
echo 'send kdeconnect.lock.request {"setLocked": false}' >&7

# 5
echo 'file from phone.txt open' >&7
until_ok test -s "$HOME/Downloads/from phone.txt"
check "a file arrives" "hello from the phone" "$(cat "$HOME/Downloads/from phone.txt" 2>/dev/null)"
until_ok test -s "$tmp/opened"
check "its sender asked to open it" "file://$HOME/Downloads/from%20phone.txt" "$(cat "$tmp/opened")"
check "which was not obeyed" 1 "$(grep -c 'a sender asked to open' "$tmp/engine.log")"
arrived() { [[ $(jq -rs 'map(select(.title | startswith("Received"))) | length' "$tmp/notices") == 1 ]]; }
until_ok arrived
check "one notification for it" "Received from “Test phone”|from phone.txt|open,Open,show,Show in Folder" "$(jq -rs 'map(select(.title | startswith("Received")))[] | "\(.title)|\(.body)|\(.actions | join(","))"' "$tmp/notices")"
echo 'send kdeconnect.share.request {"url": "https://example.org/page?of=2&for=me#end"}' >&7
until_ok test -s "$tmp/browsed"
check "a page of the web opens in the browser" "1 https://example.org/page?of=2&for=me#end" "$(cat "$tmp/browsed" 2>/dev/null)"
echo '{"type":"lock","locked":true}' >&6
until_ok loads "$open_at_pairing"
check "closed again at the lock" "$open_at_pairing" "$(loaded)"
echo 'file locked.txt quiet' >&7
sleep 1
check "no file comes while the session is locked" no "$([[ -e $HOME/Downloads/locked.txt ]] && echo yes || echo no)"
echo '{"type":"lock","locked":false}' >&6
until_ok loads "$open_unlocked"
check "the refused packets said nothing back" "" "$(grep -o '^<< kdeconnect.\(runcommand\|clipboard\|lock\)' "$tmp/phone.log" | head -1)"

# 6
check "files are switched off" "()" "$(connect SetPermission "$phone" files false)"
check "at once" "$open_at_pairing" "$(loaded)"
echo 'file late.txt quiet' >&7
check "a plugin outside the switches is refused" 1 "$(connect SetPermission "$phone" mousepad true | grep -c Error.Unknown)"
check "ring" "()" "$(connect Ring "$phone")"
until_ok grep -q '^<< kdeconnect.findmyphone.request' "$tmp/phone.log"
check "the phone rings" 1 "$(grep -c '^<< kdeconnect.findmyphone.request' "$tmp/phone.log")"
check "no file came while files were off" no "$([[ -e $HOME/Downloads/late.txt ]] && echo yes || echo no)"
kill "$engine_pid" "$connect_pid"
wait "$engine_pid" "$connect_pid" 2>/dev/null
start_connect
start_engine
start_phone 2
until_ok phone_is .reachable true
start_shell 2
echo '{"type":"lock","locked":false}' >&6
sleep 1
check "the choice is kept after a restart" "$open_at_pairing" "$(loaded)"
check "files are switched on again" "()" "$(connect SetPermission "$phone" files true)"
until_ok loads "$open_unlocked"
check "in the engine's own file too" "$open_unlocked" "$(enabled "$phone")"
kill "$engine_pid"
wait "$engine_pid" 2>/dev/null
kill "$connect_pid"
wait "$connect_pid" 2>/dev/null
check "stopped, what needs an unlocked session is closed there" "$open_at_pairing" "$(enabled "$phone")"
start_connect
start_engine
start_phone 3
until_ok phone_is .reachable true
check "Unpair" "()" "$(connect Unpair "$phone")"
until_ok phone_is .pairing none
check "it is a stranger again" none "$(state ".devices[] | select(.id == \"$phone\") | .pairing")"

# 7
start_shell 3
echo '{"type":"lock","locked":false}' >&6
check "a pairing asked from here" "()" "$(connect RequestPairing "$phone")"
until_ok phone_is .pairing asked
code=$(state ".devices[] | select(.id == \"$phone\") | .code")
echo accept >&7
until_ok phone_is .pairing confirming
check "accepted there, it waits for the answer here, with the same code" "confirming $code" "$(state ".devices[] | select(.id == \"$phone\") | \"\(.pairing) \(.code)\"")"
echo 'file unconfirmed.txt quiet' >&7
sleep 1
check "and may do nothing" "| no" "$(loaded)| $([[ -e $HOME/Downloads/unconfirmed.txt ]] && echo yes || echo no)"
check "the answer" "()" "$(connect AnswerPairing "$phone" true)"
until_ok loads "$open_unlocked"
check "opens what a pairing opens" "paired $open_unlocked" "$(state ".devices[] | select(.id == \"$phone\") | .pairing") $(loaded)"
connect Unpair "$phone" >/dev/null
until_ok phone_is .pairing none
connect RequestPairing "$phone" >/dev/null
until_ok phone_is .pairing asked
echo accept >&7
until_ok phone_is .pairing confirming
check "another code" "()" "$(connect AnswerPairing "$phone" false)"
until_ok phone_is .pairing none
check "it is unpaired" "none false" "$(state ".devices[] | select(.id == \"$phone\") | .pairing") $(engine "$K/devices/$phone" org.freedesktop.DBus.Properties.Get org.kde.kdeconnect.device isPaired | grep -o 'true\|false')"

finish
