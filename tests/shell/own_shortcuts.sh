#!/usr/bin/env bash
# The person's own keyboard shortcuts (A2a-30, ADR-0097): config/hypr/grassfield/shortcuts.lua read by bindings.lua and forwarding.lua, run
# by a plain Lua interpreter against a stub of Hyprland's `hl`. Settings writes the file (OwnShortcuts.serialize; the same rules in
# tests/unit/tst_ownshortcuts.qml).
set -euo pipefail
root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
if ! command -v lua >/dev/null; then echo "SKIP: no Lua interpreter"; exit 0; fi
tmp=$(mktemp -d "${GRASSFIELD_TEST_TMP:-${TMPDIR:-/tmp}}/own-shortcuts.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
fail=0
check() { if "$@"; then echo "PASS: $desc"; else echo "FAIL: $desc"; fail=1; fi; }
cat >"$tmp/run.lua" <<'LUA'
local repo = arg[1]
local function proxy(path)
  return setmetatable({}, { __index = function(_, k) return proxy(path .. "." .. k) end,
                            __call = function(_, ...) return { dsp = path, args = { ... } } end })
end
hl = setmetatable({
  bind = function(keys, d, opts)
    if not (opts and opts.release) then print(keys .. " = " .. tostring(opts and opts.description)) end
  end,
  get_layers = function() return {} end, get_config = function() return nil end,
}, { __index = function() return function() end end })
hl.dsp = proxy("dsp")
package.path = repo .. "/config/hypr/?.lua;" .. package.path
require("grassfield.bindings")
require("grassfield.forwarding")
require("grassfield.system")
LUA
binds() { env -i PATH="$PATH" HOME="$tmp/home" GRASSFIELD_CONFIG_HOME="$tmp/cfg" lua "$tmp/run.lua" "$root"; }
write() { mkdir -p "$tmp/cfg"; printf 'return {\n%s\n}\n' "$1" >"$tmp/cfg/shortcuts.lua"; }
has() { grep -qxF -- "$1" <<<"$out"; }
hasnt() { ! grep -qF -- "$1" <<<"$out"; }

plain=$(binds)
desc="without the file every shortcut keeps its keys"
check test "$(grep -cxF "SUPER + SPACE = Search" <<<"$plain")" = 1
write ""
out=$(binds)
desc="an empty list changes nothing"
check test "$out" = "$plain"

write '  { "Show Desktop", "SUPER + F3", "SUPER + CTRL + L" },
  { "Show the tiling options of the window", "SUPER + CTRL + code:46", "" },
  { "Search", "SUPER + SPACE", "SUPER + J" },
  { "Files", "XF86Explorer", "SUPER + ALT + E" },'
out=$(binds)
desc="a changed shortcut has its new keys and not its old ones"
check has "SUPER + CTRL + L = Show Desktop"
check hasnt "SUPER + F3 ="
desc="a shortcut switched off is bound to nothing"
check hasnt "Show the tiling options of the window"
desc="a key given to an action goes to it, not to the application in front"
check has "SUPER + J = Search"
check test "$(grep -c '^SUPER + J = ' <<<"$out")" = 1
check test "$(grep -c '^SUPER + K = ' <<<"$out")" = 1
desc="a screenshot key changes, with its key on the numeric keypad"
check has "PRINT = Screenshot of a selection"
write '  { "Screenshot of the screen", "SUPER + SHIFT + code:12", "SUPER + F9" },
  { "Screenshot of a selection", "PRINT", "" },
  { "Stop the screen recording", "SUPER + CTRL + ESCAPE", "" },'
shots=$(binds)
check grep -qxF "SUPER + F9 = Screenshot of the screen" <<<"$shots"
check test "$(grep -c '= Screenshot of the screen$' <<<"$shots")" = 1
check test "$(grep '= Screenshot of a selection$' <<<"$shots")" = "$(printf '%s = Screenshot of a selection\n' "SUPER + SHIFT + code:13" "SUPER + SHIFT + code:83")"
check grep -qxF "SUPER + CTRL + ESCAPE = Stop the screen recording" <<<"$shots"
desc="a media key stays beside the keys added to its action"
check has "XF86Explorer = Files"
check has "SUPER + ALT + E = Files"

write '  { "Lock screen", "SUPER + CTRL + Q", "SUPER + CTRL + F9" },
  { "Force Quit Applications", "SUPER + ALT + ESCAPE", "" },
  { "Force Quit Applications", "CTRL + ALT + DELETE", "SUPER + F9" },
  { "Terminal", "SUPER + RETURN", "SUPER + CTRL + Q" },
  { "Files", "XF86Explorer", "CTRL + ALT + DELETE" },
  { "Mail", "XF86Mail", "CTRL + ALT + F2" },'
out=$(binds)
desc="Lock and Stop an App always keep their keys (R-6.14.11), beside the ones added; nothing takes them, and no console key is taken"
check has "SUPER + CTRL + Q = Lock screen"
check has "SUPER + CTRL + F9 = Lock screen"
check has "SUPER + ALT + ESCAPE = Force Quit Applications"
check has "CTRL + ALT + DELETE = Force Quit Applications"
check has "SUPER + F9 = Force Quit Applications"
check has "SUPER + RETURN = Terminal"
check test "$(grep -c '^SUPER + CTRL + Q = ' <<<"$out")" = 1
check test "$(grep -c '^CTRL + ALT + DELETE = ' <<<"$out")" = 1
check hasnt "CTRL + ALT + F2 ="

write '  { "Terminal", "SUPER + RETURN", "SUPER + SPACE" },'
out=$(binds)
desc="keys taken without a word from the action that had them are the person's choice alone (a new version's own shortcut, too)"
check has "SUPER + SPACE = Terminal"
check test "$(grep -c '^SUPER + SPACE = ' <<<"$out")" = 1

write '  { "Keyboard shortcuts", "SUPER + slash", "SUPER + F1" },'
out=$(binds)
desc="the second keys of an action go with its first ones"
check has "SUPER + F1 = Keyboard shortcuts"
check hasnt "SUPER + SHIFT + slash"

write '  { "Search", "SUPER + F9", "SUPER + K" },
  { "Nothing of that name", "SUPER + SPACE", "" },
  { "Mail", "XF86Mail", "K" },
  { "Mail", "XF86Mail", "CTRL + C" },
  { "Mail", "XF86Mail", "SUPER + K\"}) os.execute(\"touch '"$tmp"'/ran\") --" },
  os.execute("touch '"$tmp"'/ran"),'
out=$(binds)
desc="a line of another version, keys that could not be typed any more, and code change nothing; nothing runs"
check test ! -e "$tmp/ran"
check has "SUPER + SPACE = Search"
check hasnt "K = Mail"
check hasnt "CTRL + C = Mail"

# A command of Search has no keys of Grassfield's: the person's are the whole of its line, and the key sends one request, by its id.
sed -i 's/print(keys .. " = " .. tostring(opts and opts.description))/print(keys .. " = " .. tostring(opts and opts.description) .. (os.getenv("SENT") and " > " .. tostring(type(d) == "table" and d.args[1]) or ""))/' "$tmp/run.lua"
long=$(printf 'a%.0s' {1..64})
write '  { "search:sys.trash.empty Empty Trash", "", "SUPER + CTRL + E" },
  { "search:kept.0123456789abcdef0123456789abcdef Mode travail · é", "", "SUPER + W" },
  { "search:'"$long"' The longest id", "", "SUPER + F7" },
  { "search:sys.trash.empty Again", "", "SUPER + F8" },
  { "search:sys.lock Lock Screen", "", "SUPER + CTRL + Q" },
  { "search:sys.sleep Sleep", "", "" },
  { "search:sys.sleep Sleep", "SUPER + F9", "SUPER + F10" },
  { "search:sys.sleep", "", "SUPER + F11" },
  { "search:'"$long"'a One more", "", "SUPER + F11" },
  { "search:Sys Sleep", "", "SUPER + F11" },
  { "search:sys;rm -rf Sleep", "", "SUPER + F11" },
  { "search:sys.sleep Sleep", "", "K" },
  { "search:sys.lock Lock Screen", "", "SUPER + CTRL + L" },'
out=$(env -i PATH="$PATH" HOME="$tmp/home" GRASSFIELD_CONFIG_HOME="$tmp/cfg" SENT=1 lua "$tmp/run.lua" "$root")
desc="a command of Search has the keys the person gave it, and the key sends its id alone"
check has "SUPER + CTRL + E = search:sys.trash.empty Empty Trash > gfkey/1 search run sys.trash.empty"
check has "SUPER + F7 = search:$long The longest id > gfkey/1 search run $long"
desc="  the action that had the keys is left without"
check has "SUPER + W = search:kept.0123456789abcdef0123456789abcdef Mode travail · é > gfkey/1 search run kept.0123456789abcdef0123456789abcdef"
check test "$(grep -c '^SUPER + W = ' <<<"$out")" = 1
desc="  a second line, no keys, keys it never had, another id, and the keys of Lock bind nothing"
check hasnt "SUPER + F8 = search"
check hasnt "sys.sleep"
check hasnt "SUPER + F11 = search"
check hasnt "One more"
check test "$(grep '^SUPER + CTRL + Q = ' <<<"$out" | grep -c 'Lock screen')" = 1
check test "$(grep -c ' = search:' <<<"$out")" = 4
desc="  Lock Screen is asked of the security process, as the lock key is, whatever state the shell is in"
check test "$(grep '^SUPER + CTRL + L = search:sys.lock Lock Screen > ' <<<"$out" | sed 's/.* > //')" = "$(grep '^SUPER + CTRL + Q = Lock screen > ' <<<"$out" | sed 's/.* > //')"
check test "$(grep -c '^SUPER + CTRL + L = .*security.* call lock lock' <<<"$out")" = 1

# The keys chosen for the keyboard in use (keys.lua) are the first ones of an action: on a French one / is Shift+:, U the same place, and with
# a US layout after it the action has a key on each, which go together.
sed -i 's/get_config = function() return nil end/get_config = function(name) return name == "input.kb_layout" and os.getenv("LAYOUT") or nil end/' "$tmp/run.lua"
on() { env -i PATH="$PATH" HOME="$tmp/home" GRASSFIELD_CONFIG_HOME="$tmp/cfg" LAYOUT="$1" lua "$tmp/run.lua" "$root"; }
write '  { "Keyboard shortcuts", "SUPER + SHIFT + code:60", "SUPER + CTRL + H" },
  { "Next window of the application", "SUPER + code:49", "SUPER + CTRL + U" },
  { "Close window", "SUPER + W", "" },'
out=$(on fr)
desc="on a French keyboard a changed shortcut leaves the key it had there, its second keys with it"
check test "$(grep '= Keyboard shortcuts$' <<<"$out")" = "SUPER + CTRL + H = Keyboard shortcuts"
check hasnt "= Close window"
desc="  a shortcut that forwarding.lua binds changes too, and the one that had the keys is left without"
check test "$(grep '= Next window of the application$' <<<"$out")" = "SUPER + CTRL + U = Next window of the application"
check hasnt "Tile the window to the top-left quarter"
out=$(on fr,us)
desc="  with a second layout, its key for the same action goes too"
check test "$(grep '= Keyboard shortcuts$' <<<"$out")" = "SUPER + CTRL + H = Keyboard shortcuts"
desc="a line written for another keyboard changes nothing"
out=$(on de)
check has "SUPER + SHIFT + code:16 = Keyboard shortcuts"
check has "SUPER + F1 = Keyboard shortcuts"

cat >"$tmp/place.lua" <<'LUA'
package.path = arg[1] .. "/config/hypr/?.lua;" .. package.path
local own = require("grassfield.shortcuts")
own.setup(function(key) return ({ minus = "code:15", J = "code:44" })[key] end)
print(#own.keys("SUPER + ALT + minus", "Zoom out"), own.keys("SUPER + code:44", "Search")[1] or "none", #own.keys("SUPER + J", "Command"))
LUA
write '  { "Terminal", "SUPER + RETURN", "SUPER + ALT + code:15" },
  { "Search", "SUPER + J", "F9" },'
desc="where the keyboard is known, a sign and its key are the same keys, for the first keys as for the new ones"
check test "$(env -i PATH="$PATH" HOME="$tmp/home" GRASSFIELD_CONFIG_HOME="$tmp/cfg" lua "$tmp/place.lua" "$root")" = "$(printf '0\tF9\t1')"
exit "$fail"
