-- Hyprland 0.57 stops a configuration that takes more than 1.5 s to read and goes on with what it read: on a computer that starts slowly
-- (a cold disk, a loaded machine) the bindings, which come late, were left out, and the session began without one shortcut, under a red bar
-- (seen on the test machine, 2026-12-26). The second reading finds every file in memory and takes a few milliseconds, so it is asked for
-- again: after a second, then after ten and after a minute, once the rush of a session's start is over (an emulated machine lost the
-- first two, 2026-12-27). Three times at most in a row: a module that fails for another reason fails again and keeps its error on screen.
-- A reading that came to its end starts the count again, so a reload hours later (Settings, an update) on a busy computer is read again too.
--
-- The count's file holds the mark of the last reading that was cut short. The command that asks for the next one goes on until Hyprland
-- took it, as a busy one drops a request it is late for, and stops as soon as the mark is no longer its own: one at most is at work.
-- (Without the mark each late answer left a loop running, each reading started another, and the session never came to rest.)
--
-- Loaded first by session.lua. The handler runs once the reading has ended, within a time of its own.

local M = {}

-- Every module a session cannot be whole without (the ones that may be absent are left out: probe, qttheme, compositor).
M.MODULES = {
  "core", "omarchy", "input", "displays", "apps", "attention", "cursor", "looknfeel", "placement", "privacy", "stacking", "windows",
  "shortcuts", "keysigns", "keys", "bindings", "forwarding", "autostart", "system",
}
M.WAITS = { 1, 10, 60 } -- seconds before each new reading

local function count_file()
  local dir, instance = os.getenv("XDG_RUNTIME_DIR"), os.getenv("HYPRLAND_INSTANCE_SIGNATURE")
  if not dir or dir == "" or not instance or not instance:match("^[%w_%-]+$") then return nil end
  return dir .. "/hypr/" .. instance .. "/grassfield-config-tries"
end

-- Hyprland's own `require` reports a module that failed and leaves an empty table in its place (0.57, safeLuaRequire).
function M.missing()
  local out = {}
  for _, name in ipairs(M.MODULES) do
    local loaded = package.loaded["grassfield." .. name]
    if not loaded or (type(loaded) == "table" and next(loaded) == nil) then out[#out + 1] = name end
  end
  return out
end

function M.check()
  local missing = M.missing()
  local path = count_file()
  if #missing == 0 then
    if path then os.remove(path) end
    return false
  end
  if not path then return false end
  local f = io.open(path, "r")
  local tries = f and tonumber((f:read("l") or ""):match("^%d+")) or 0
  if f then f:close() end
  f = io.open(path, "w")
  if not f then return false end
  local mark = string.format("%d %d %.6f", tries + 1, os.time(), os.clock())
  f:write(mark, "\n")
  f:close()
  local wait = M.WAITS[tries + 1]
  if not wait then return false end
  print("grassfield: the configuration was not read to its end (" .. table.concat(missing, ", ") .. " missing): reading it again")
  -- At the session's start Hyprland answers only once it is up; 6 is hyprctl's "didn't respond in time".
  hl.exec_cmd(string.format("f='%s'; m='%s'; sleep %d; for k in $(seq 60); do [ \"$(cat \"$f\" 2>/dev/null)\" = \"$m\" ] || exit 0; "
    .. "hyprctl reload >/dev/null 2>&1 && exit 0; [ $? -eq 6 ] && sleep 20 || sleep 1; done", path:gsub("'", "'\\''"), mark, wait))
  return true
end

hl.on("config.reloaded", function() pcall(M.check) end)

return M
