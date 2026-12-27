#!/usr/bin/env bash
# config/hypr/grassfield/whole.lua: a configuration Hyprland stopped before its end is read again, three times at most in a row and later each time, by one command at a time, at the start
# of the session as hours later; one read to its end asks for nothing. Every module of the folder is watched, or named here.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
lua=$(command -v lua5.5 || command -v lua || true)
[[ -n $lua ]] || { echo "SKIP: no Lua interpreter"; exit 0; }
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/whole.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fail=0
check() { if "$@"; then echo "PASS: $desc"; else echo "FAIL: $desc"; fail=1; fi; }
mkdir -p "$tmp/hypr/sig_1"
cat >"$tmp/case.lua" <<'LUA'
package.path = arg[1] .. "/config/hypr/?.lua;" .. package.path
local asked, handler, command = 0, nil, nil
hl = { on = function(name, f) assert(name == "config.reloaded"); handler = f end,
  exec_cmd = function(c) assert(asked == 0 and c:find("hyprctl reload")); asked = tonumber(c:match("; sleep (%d+); ")); command = c end }
print = function() end
local M = require("grassfield.whole")
local function read(lost) -- one reading of the configuration: every module there, but `lost`
  for _, m in ipairs(M.MODULES) do package.loaded["grassfield." .. m] = m ~= lost and true or {} end
  asked = 0; handler(); io.write(asked, " ")
end
if arg[2] == "command" then read("keys"); io.open(arg[3], "w"):write(command); if arg[4] then read(arg[4] ~= "whole" and "keys" or nil) end; return end
read(); read("keys"); read("bindings"); read("keys"); read("keys"); read(); read("input"); read(); read("core"); read()
local listed = {}
for _, m in ipairs(M.MODULES) do listed[m] = true end
for i = 2, #arg do if not listed[arg[i]] then io.write("unwatched:", arg[i], " ") end end
LUA
modules=(); for f in "$root"/config/hypr/grassfield/*.lua; do modules+=("$(basename "$f" .lua)"); done
out=$(XDG_RUNTIME_DIR=$tmp HYPRLAND_INSTANCE_SIGNATURE=sig_1 "$lua" "$tmp/case.lua" "$root" "${modules[@]}" 2>&1 || true)
desc="read again after 1, 10 and 60 seconds, then no more; from the start again after a whole reading (${out%% u*})"
check test "$(cut -d' ' -f1-10 <<<"$out")" = "0 1 10 60 0 0 1 0 1 0"
desc="every module is watched but those that may be absent"
check test "$(grep -o 'unwatched:[a-z]*' <<<"$out" | cut -d: -f2 | sort | tr '\n' ' ')" = "compositor probe qttheme whole "
out=$(env -u XDG_RUNTIME_DIR HYPRLAND_INSTANCE_SIGNATURE='../x' "$lua" "$tmp/case.lua" "$root" 2>&1 || true)
desc="without a folder for the count, nothing is asked for"
check test "$(cut -d' ' -f1-10 <<<"$out")" = "0 0 0 0 0 0 0 0 0 0"

# The command itself, with a hyprctl that answers $1 (its exit codes, in turn, then 0) and may have the configuration read meanwhile.
mkdir -p "$tmp/bin"
# shellcheck disable=SC2016
printf '#!/bin/sh\necho "sleep $1" >>"%s/did"\n' "$tmp" >"$tmp/bin/sleep"
cat >"$tmp/bin/hyprctl" <<SH
#!/bin/sh
echo reload >>"$tmp/did"
n=\$(grep -c reload "$tmp/did"); set -- \$(cat "$tmp/codes"); shift \$((n - 1)) 2>/dev/null || set -- 0
[ "\${1:-0}" != read ] || { echo "4 0 0" >"$tmp/hypr/sig_1/grassfield-config-tries"; exit 6; }
[ "\${1:-0}" != whole ] || { rm "$tmp/hypr/sig_1/grassfield-config-tries"; exit 6; }
exit "\${1:-0}"
SH
chmod +x "$tmp/bin/sleep" "$tmp/bin/hyprctl"
did() { # <hyprctl's answers> [what a later reading lost before the command starts]
  rm -f "$tmp/did" "$tmp/hypr/sig_1/grassfield-config-tries"; : >"$tmp/did"; echo "$1" >"$tmp/codes"
  XDG_RUNTIME_DIR=$tmp HYPRLAND_INSTANCE_SIGNATURE=sig_1 "$lua" "$tmp/case.lua" "$root" command "$tmp/command" "${@:2}" >/dev/null || return
  PATH=$tmp/bin:$PATH timeout 60 sh "$tmp/command"
  paste -sd, "$tmp/did"
}
desc="one reload, when Hyprland takes it"; check test "$(did 0)" = "sleep 1,reload"
desc="asked again until Hyprland is up"; check test "$(did "4 4 0")" = "sleep 1,reload,sleep 1,reload,sleep 1,reload"
desc="asked again later when a busy one drops it"; check test "$(did "6 0")" = "sleep 1,reload,sleep 20,reload"
desc="no more once it was read, though the answer came too late"; check test "$(did "read 0")" = "sleep 1,reload,sleep 20"
desc="no more once it was read whole"; check test "$(did "whole 0")" = "sleep 1,reload,sleep 20"
desc="a later reading takes its place"; check test "$(did 0 keys)" = "sleep 1"
desc="a later whole one ends it"; check test "$(did 0 whole)" = "sleep 1"
exit "$fail"
