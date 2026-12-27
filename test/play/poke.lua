-- A probe for the harness: writes variables of the program at given times.
-- BATTY_MAP the link map. BATTY_POKES "TIME NAME OFFSET VALUE; ...". With
-- BATTY_LOADING, the file that gets Layer 2 when the game starts its own work.
local pinesy = ...
local mem = manager.machine.devices[":maincpu"].spaces["program"]
local at, list = {}, {}
for l in io.lines(os.getenv("BATTY_MAP")) do
    local n, a = l:match("^_([%w_]+)%s+= %$(%x+) ;")
    if n then at[n] = tonumber(a, 16) end
end
for t, n, o, v in os.getenv("BATTY_POKES"):gmatch("([%d.]+) ([%w_]+) (%d+) (%d+)") do
    list[#list + 1] = { tonumber(t), assert(at[n], n) + tonumber(o), tonumber(v) }
end
POKES = emu.add_machine_frame_notifier(function()
    local now = manager.machine.time:as_double()
    for i = #list, 1, -1 do
        if now >= list[i][1] then mem:write_u8(list[i][2], list[i][3]); table.remove(list, i) end
    end
end)

local loading = os.getenv("BATTY_LOADING")
if loading ~= "" then
    -- sys_start writes this after the start-up, and before the menu is drawn. The
    -- C start-up clears it earlier, so the last write counts.
    LOADED = mem:install_write_tap(at.hz60, at.hz60, "loaded", function()
        if manager.machine.time:as_double() < 7 then return end
        local f = io.open(loading, "wb")
        f:write(pinesy.ram_read(0x40000 + 9 * 0x4000, 0xC000)); f:close()
    end)
end
