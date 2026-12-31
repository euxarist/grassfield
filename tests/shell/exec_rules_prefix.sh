#!/usr/bin/env bash
# Hyprland's exec reads a leading `[...]` as window rules for the window the command opens, not as shell: a key whose
# command starts with the shell test `[ -f ... ]` loses that test and runs the rest, `&& ...`, as a broken command, so
# the key does nothing (Ctrl-Super-X, dictation). bindings.lua runs under a stub of `hl` in a real session's environment,
# with every optional tool present (grassfield.probe answers yes), and no exec command may start with `[`.
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/exec-rules.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fail=0
check() { if "$@"; then echo "PASS: $desc"; else echo "FAIL: $desc"; fail=1; fi; }

if ! command -v lua >/dev/null; then
  echo "SKIP: no Lua interpreter (exec rules prefix)"
  exit 0
fi

cat >"$tmp/run.lua" <<'LUA'
local repo = arg[1]
package.path = repo .. "/config/hypr/?.lua;" .. package.path
local execs = {}
local function proxy(path)
  return setmetatable({}, { __index = function(_, k) return proxy(path .. "." .. k) end,
                            __call = function(_, ...)
                              local args = { ... }
                              if path == "dsp.exec_cmd" then execs[#execs + 1] = tostring(args[1]) end
                              return { dsp = path, args = args }
                            end })
end
package.preload["grassfield.probe"] = function() return { on_path = function() return true end } end
hl = setmetatable({ bind = function() end }, { __index = function() return function() end end })
hl.dsp = proxy("dsp")
package.path = repo .. "/config/hypr/?.lua;" .. package.path
require("grassfield.bindings")
for _, c in ipairs(execs) do print(c) end
LUA

out=$(env -u GRASSFIELD_DEV GRASSFIELD_SESSION=1 lua "$tmp/run.lua" "$root")
desc="the bindings start commands at all (the stub saw exec commands)"
check bash -c '[ -n "$1" ]' _ "$out"
desc="the dictation key's command is among them"
check bash -c 'grep -q "dictation" <<<"$1"' _ "$out"
desc="no exec command starts with [ (Hyprland would read it as window rules)"
check bash -c '! grep -qE "^[[:space:]]*\[" <<<"$1"' _ "$out"

# Which computers have the key, and what it starts (Omarchy 4.6 dictates with Superwhisper by default, Hex is its other choice).
cat >"$tmp/dictation.lua" <<'LUA'
local repo, there = arg[1], "," .. arg[2] .. ","
package.path = repo .. "/config/hypr/?.lua;" .. package.path
local commands = {}
local function proxy(path)
  return setmetatable({}, { __index = function(_, k) return proxy(path .. "." .. k) end,
                            __call = function(_, ...) return { dsp = path, args = { ... } } end })
end
package.preload["grassfield.probe"] = function()
  return { on_path = function(name) return there:find("," .. name .. ",", 1, true) ~= nil end, read_file = function() return nil, true end }
end
hl = setmetatable({ bind = function(_, d) if type(d) == "table" and d.args then commands[#commands + 1] = tostring(d.args[1]) end end },
  { __index = function() return function() end end })
hl.dsp = proxy("dsp")
require("grassfield.bindings")
for _, c in ipairs(commands) do if c:find("omarchy-dictation", 1, true) then print(c) end end
LUA
key() { # chosen tool ("" for no file), programs installed
  rm -rf "$tmp/config"
  mkdir -p "$tmp/config/omarchy/defaults"
  [[ -z $1 ]] || printf '%s\n' "$1" >"$tmp/config/omarchy/defaults/dictation"
  env -u GRASSFIELD_DEV -u GRASSFIELD_CONFIG_HOME GRASSFIELD_SESSION=1 XDG_CONFIG_HOME="$tmp/config" lua "$tmp/dictation.lua" "$root" "$2"
}
bound() { [[ -n $(key "$1" "$2") ]]; }
unbound() { [[ -z $(key "$1" "$2") ]]; }
desc="Superwhisper alone has the dictation key"; check bound superwhisper superwhisper
desc="Hex alone has it"; check bound hex hex
desc="Voxtype alone has it, chosen or not"; check bash -c 'exit $(($1 + $2))' _ "$(bound "" voxtype; echo $?)" "$(bound voxtype voxtype; echo $?)"
desc="a chosen tool that was removed leaves it to Voxtype"; check bound superwhisper voxtype
desc="no tool, no key"; check unbound superwhisper ""
desc="a name that is not one is not looked for"; check unbound "../hex" hex

# The command itself, with stand-ins for the programs.
mkdir -p "$tmp/bin" "$tmp/config/grassfield"
stand_in() { printf '#!/bin/bash\n%s\n' "$2" >"$tmp/bin/$1"; chmod +x "$tmp/bin/$1"; }
starts() { # chosen tool, programs installed: what the key starts
  local command; command=$(key "$1" "$2")
  mkdir -p "$tmp/config/grassfield"
  echo "{\"keyboard\": {\"dictation\": $3}}" >"$tmp/config/grassfield/grassfield.json"
  rm -f "$tmp"/bin/*
  stand_in omarchy-dictation 'echo "omarchy $1"'
  stand_in omarchy-default-dictation '[[ -s $XDG_CONFIG_HOME/omarchy/defaults/dictation ]] && cat "$XDG_CONFIG_HOME/omarchy/defaults/dictation"'
  for program in ${2//,/ }; do stand_in "$program" "echo \"$program \$*\""; done
  XDG_CONFIG_HOME="$tmp/config" PATH="$tmp/bin:/usr/bin:/bin" sh -c "$command" || true
}
is() { [[ $1 == "$2" ]] || { echo "  got: $1"; return 1; }; }
desc="it starts the chosen tool through Omarchy"; check is "$(starts superwhisper superwhisper true)" "omarchy toggle"
desc="it starts Voxtype where the chosen tool was removed"; check is "$(starts superwhisper voxtype true)" "voxtype record toggle"
desc="it starts Voxtype where nothing was chosen"; check is "$(starts "" voxtype true)" "voxtype record toggle"
desc="it starts nothing while the switch is off"; check is "$(starts superwhisper superwhisper false)" ""

exit $fail
