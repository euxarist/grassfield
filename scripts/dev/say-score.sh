#!/usr/bin/env bash
# How well a local model turns a sentence into actions (ADR-0094 D-10): the 100 sentences of tests/fixtures/say/sentences.json, French
# and English, sent to the Ollama of this computer with the very request and the very checks of Search (shell/search/Say.js). It
# prints each sentence the model missed and one RESULT line. Nothing is run and nothing is changed: the answers are only compared.
# Usage: scripts/dev/say-score.sh MODEL        a name of `ollama list`; exits 0 when the model passes, 1 when it does not, 2 on an error
#        SAY_APPS=1 scripts/dev/say-score.sh …  the request with the actions in Grassfield's apps (docs/specs/say.md section 6), whatever the model passed with; its
#                                               100 sentences are SAY_SENTENCES=tests/fixtures/say/apps.json, and the first 100 count again with it
#        scripts/dev/say-score.sh claude|codex  the same sentences to the service, through grassfield-ask: they leave this computer, and
#                                               the hundred questions count on the account. It stops when the account is refused.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
if [[ $# != 1 ]]; then
  sed -n '2,10p' "$0" | cut -c3-
  exit 2
fi
command -v qs >/dev/null || { echo "say-score: Quickshell (qs) is not installed" >&2; exit 2; }
service=""
ask=${SAY_ASK:-/usr/lib/grassfield/grassfield-ask}
case $1 in
  claude | codex)
    service=$1
    [[ -x $ask ]] || { echo "say-score: $ask is not there" >&2; exit 2; }
    [[ ${SAY_SENTENCES:-} != *menus* ]] || { echo "say-score: the menus go to no service" >&2; exit 2; }
    ;;
esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/gf-say.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/cfg" "$tmp/state"
mkdir -m 700 "$tmp/runtime"
cp "$root/scripts/dev/say-score.d/shell.qml" "$tmp/cfg/shell.qml"
for module in search platform; do
  ln -s "$root/shell/$module" "$tmp/cfg/$module"
done
status=0
if [[ $service != "" ]]; then
  # The helper starts a unit of the person's own session: its real runtime folder, and the network as it is.
  env -u WAYLAND_DISPLAY -u HYPRLAND_INSTANCE_SIGNATURE QT_QPA_PLATFORM=offscreen XDG_STATE_HOME="${XDG_STATE_HOME:-$HOME/.local/state}" SAY_SERVICE="$service" SAY_ASK="$ask" \
    SAY_SENTENCES="${SAY_SENTENCES:-$root/tests/fixtures/say/sentences.json}" qs -p "$tmp/cfg" --no-color 2>&1 | tee "$tmp/out" | sed -un 's/.*say-score: //p' || status=$?
  if ! grep -q 'say-score: RESULT' "$tmp/out"; then
    grep -q 'say-score: STOP' "$tmp/out" || tail -n 20 "$tmp/out" >&2
    exit 2
  fi
  exit "$status"
fi
# No proxy: the request is for this computer only. Each sentence shows as it is answered: a model without a graphics card takes minutes.
env -u WAYLAND_DISPLAY -u HYPRLAND_INSTANCE_SIGNATURE -u http_proxy -u https_proxy -u all_proxy -u HTTP_PROXY -u HTTPS_PROXY -u ALL_PROXY QT_QPA_PLATFORM=offscreen \
  XDG_RUNTIME_DIR="$tmp/runtime" XDG_STATE_HOME="$tmp/state" SAY_MODEL="$1" SAY_SENTENCES="${SAY_SENTENCES:-$root/tests/fixtures/say/sentences.json}" \
  qs -p "$tmp/cfg" --no-color 2>&1 | tee "$tmp/out" | sed -un 's/.*say-score: //p' || status=$?
if ! grep -q 'say-score: RESULT' "$tmp/out"; then
  grep -q 'say-score: STOP' "$tmp/out" || tail -n 20 "$tmp/out" >&2
  exit 2
fi
exit "$status"
