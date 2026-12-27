-- The person's own keyboard shortcuts (ADR-0097). Settings > Keyboard > Keyboard Shortcuts writes shortcuts.lua beside keyboard.lua, one
-- line for each shortcut that is not Grassfield's own any more:
--   { "Lock screen", "SUPER + CTRL + Q", "SUPER + CTRL + K" },     the action, the keys it had, the keys it has
--   { "Show Desktop", "SUPER + F3", "" },                          no keys: switched off
-- Read as text, never run (as input.lua's read_table), and only keys can come from it: what an action does stays in bindings.lua. A line
-- acts on a bind only when both its action and its first keys are that bind's, so one written for another version of Grassfield changes
-- nothing. A key the person gave to an action is that action's alone: every other bind of the same keys is left out, those of the
-- application in front (forwarding.lua) included. Three actions always keep their own keys (KEPT, cahier des charges R-6.14.11): the
-- person's are added to them, and no line can switch them off or give their keys to another action. bindings.lua and forwarding.lua ask
-- M.keys for each bind; the shell has them read again when the file changes (shell/platform/SessionConfig.qml).
-- The rules are those of ui/Grassfield/Ui/OwnShortcuts.js, which writes the file.
--
-- A command of Search has no keys of Grassfield's; the person's are the whole of its line:
--   { "search:sys.trash.empty Empty Trash", "", "SUPER + CTRL + E" },     its id and its name, nothing, its keys
-- bindings.lua binds each of M.commands to one request, `search run <id>`: the shell runs the command by that id, and only one that has a line here.
-- The name is shown in the lists of shortcuts and nothing else.

local M = {}

local MODIFIERS = { SUPER = true, CTRL = true, ALT = true, SHIFT = true }
-- Keys bound by their place, by the name they have in the list (OwnShortcuts.js keyName).
local PLACES = { ["code:30"] = "U", ["code:31"] = "I", ["code:44"] = "J", ["code:45"] = "K", ["code:46"] = "L", ["code:32"] = "O", ["code:33"] = "P", ["code:19"] = "0" }
for n = 1, 9 do PLACES["code:" .. (n + 9)] = tostring(n) end

-- The actions that keep their own keys whatever the file says, and those keys.
local KEPT = {
  ["Lock screen"] = { "SUPER + CTRL + Q" },
  ["Force Quit Applications"] = { "SUPER + ALT + ESCAPE", "CTRL + ALT + DELETE" },
  ["Stop the screen recording"] = { "SUPER + CTRL + ESCAPE" },
}

local function split(keys)
  local held, key = {}, nil
  for token in (keys .. "+"):gmatch("%s*(.-)%s*%+") do
    if MODIFIERS[token] then held[token] = true
    elseif key == nil and token ~= "" then key = token
    else return nil end
  end
  if key == nil then return nil end
  return held, key
end

-- Where a letter or a sign is on the keyboard ("code:24", nil when it is not known): set by whoever knows its layout (M.setup), so that two
-- names of one key are the same keys.
M.place = nil

-- One spelling for the same keys: the modifiers in one order, then the key by its place where it is known, else by its name.
function M.canonical(keys)
  local held, key = split(keys)
  if not held then return keys end
  local out = {}
  for _, name in ipairs({ "SUPER", "CTRL", "ALT", "SHIFT" }) do if held[name] then out[#out + 1] = name end end
  if M.place then
    out[#out + 1] = key:match("^code:") and key or M.place(key) or key:upper()
  else
    out[#out + 1] = PLACES[key] or key:upper()
  end
  return table.concat(out, "+")
end

-- Keys a person may choose: with Super, or with two of Ctrl, Alt and Shift of which one is not Shift, or a function key. A letter alone
-- could not be typed any more, and Ctrl with a letter belongs to the applications. Ctrl+Alt+F1 to F12 are the system's consoles.
function M.valid(keys)
  if type(keys) ~= "string" or #keys > 64 then return false end
  local held, key = split(keys)
  if not held or not (key:match("^[%w_]+$") or key:match("^code:%d%d?%d?$")) or key:match("^XF86") then return false end
  if key:match("^F%d%d?$") then return not (held.CTRL and held.ALT) end
  local others = (held.CTRL and 1 or 0) + (held.ALT and 1 or 0) + (held.SHIFT and 1 or 0)
  return held.SUPER == true or (others >= 2 and (held.CTRL or held.ALT) ~= nil)
end

function M.path()
  local dev = os.getenv("GRASSFIELD_CONFIG_HOME")
  if dev and dev ~= "" then return dev .. "/shortcuts.lua" end
  local xdg = os.getenv("XDG_CONFIG_HOME")
  local base = (xdg and xdg ~= "") and xdg or ((os.getenv("HOME") or "") .. "/.config")
  return base .. "/grassfield/shortcuts.lua"
end

-- {[action .. "\0" .. its first keys, canonical] = keys now ("" for none)} and the set of the keys given.
function M.read(path)
  local changes, given, known = {}, {}, {}
  M.kept, M.commands = {}, {}
  for action, own in pairs(KEPT) do
    for _, keys in ipairs(own) do M.kept[M.canonical(M.chord and M.chord(keys) or keys)] = action end
  end
  local f = io.open(path or M.path(), "r")
  if not f then return changes, given end
  local text = f:read(65536) or ""
  f:close()
  for line in text:gmatch("[^\n]+") do
    if #line <= 300 then
      local action, first, now = line:match('^%s*{ "([^"\\]*)", "([^"\\]*)", "([^"\\]*)" },%s*$')
      local id = action and action:match('^search:([a-z][a-z0-9.%-]*) [^%c]+$')
      if action and action:match("^search:") and not (id and #id <= 64 and first == "" and now ~= "" and not known[id]) then action = nil end
      if action and (now == "" or (M.valid(now) and not given[M.canonical(now)] and not M.kept[M.canonical(now)])) then
        changes[action .. "\0" .. M.canonical(first)] = now
        if now ~= "" then given[M.canonical(now)] = true end
        if id then
          known[id] = true
          M.commands[#M.commands + 1] = { id = id, action = action, keys = now }
        end
      end
    end
  end
  return changes, given
end

-- Reads the file, with `place` for the keyboard in use (nil: keys are told apart by their names) and `chord` for the keys a shortcut has
-- there when its letter is on none of them (keys.lua; nil: the letter).
function M.setup(place, path, chord)
  M.place, M.chord = place, chord
  M.changes, M.given = M.read(path)
  return M
end
M.setup()

-- Whether these are keys the action always keeps.
function M.keeps(keys, action)
  return action ~= nil and M.kept[M.canonical(keys)] == action
end

-- The keys to bind for an action whose own keys are `keys`: a list, empty when the person switched it off or gave its keys to another.
-- A media key (XF86...) stays beside the keys the person adds to its action, and so do the keys of KEPT.
function M.keys(keys, action)
  local now = M.changes[(action or "") .. "\0" .. M.canonical(keys)]
  local kept = M.keeps(keys, action)
  if now ~= nil then
    local out = {}
    if kept or keys:match("^XF86") then out[1] = keys end
    if now ~= "" then out[#out + 1] = now end
    return out
  end
  if not kept and M.given[M.canonical(keys)] then return {} end
  return { keys }
end

-- Whether the action still has its own first keys (a second set of keys for it follows them).
function M.untouched(keys, action)
  return M.keeps(keys, action) or M.changes[action .. "\0" .. M.canonical(keys)] == nil
end

return M
