-- Runs the original in a 48K Spectrum in MAME, from the bytes of the tape, and
-- writes its state at each pass of the main loop. test/rules/run.py starts it.
--   BATTY_TAP     the tape           BATTY_LOG   the file to write
--   BATTY_LIST    what to do: lines "mode N" (0 one player, 1 two, 2 double
--                 play), "round N", "keys V N" (V for N reads), "auto SEED" (a
--                 player that follows the ball, with some random keys), and
--                 "poke PASS ADDRESS VALUE"
--   BATTY_PASSES  how many passes
--   BATTY_SNAP    a pass to save a picture at, or more with commas
-- The random numbers read the tape's own bytes, not memory that the game has
-- changed since. Nothing else of the original is different, but the menu and
-- how it gets its keys.
local out = assert(io.open(os.getenv("BATTY_LOG"), "w"))
local m = manager.machine
local cpu = m.devices[":maincpu"]
local mem = cpu.spaces["program"]
local BASE, SIZE, AT = 0x6800, 23156, 6985
local f = assert(io.open(os.getenv("BATTY_TAP"), "rb"))
local tape = f:read("a"); f:close()

local mode, round, keys, pokes, auto = 0, 0, {}, {}, nil
for l in io.lines(os.getenv("BATTY_LIST")) do
    local w, r = l:match("^(%a+)%s*(.*)")
    local a = {}
    for n in (r or ""):gmatch("%S+") do a[#a + 1] = tonumber(n) end
    if w == "mode" then mode = a[1]
    elseif w == "round" then round = a[1]
    elseif w == "auto" then auto = a[1]
    elseif w == "keys" then for _ = 1, a[2] do keys[#keys + 1] = a[1] end
    elseif w == "poke" then pokes[a[1]] = pokes[a[1]] or {}; table.insert(pokes[a[1]], { a[2], a[3] }) end
end
local PASSES = tonumber(os.getenv("BATTY_PASSES"))
local snaps = {}
for n in (os.getenv("BATTY_SNAP") or ""):gmatch("%d+") do snaps[tonumber(n)] = true end

local function put(a, ...) for i, v in ipairs { ... } do mem:write_u8(a + i - 1, v) end end
-- what the rules know: first and last address
local RANGES = { { 0x5cd8, 0x5cdd }, { 0x8d46, 0x8d4b }, { 0x8db7, 0x8df7 }, { 0x8e70, 0x8e71 }, { 0x8ed9, 0x8ed9 },
    { 0x9653, 0x9653 }, { 0x9ad0, 0x9bc1 }, { 0xa160, 0xa160 }, { 0xa270, 0xa27b }, { 0xa557, 0xa559 }, { 0xa591, 0xa591 },
    { 0xa65a, 0xa65a }, { 0xa66b, 0xa66b }, { 0xa85f, 0xa85f }, { 0xa899, 0xa899 }, { 0xa8cf, 0xa8d1 }, { 0xaa7b, 0xaa7c },
    { 0xb6f4, 0xb716 }, { 0xb7e5, 0xb7f7 }, { 0xb972, 0xb972 }, { 0xc0b8, 0xc0da } }
local function hex(a, b)
    local t = {}
    for i = a, b do t[#t + 1] = string.format("%02x", mem:read_u8(i)) end
    return table.concat(t)
end

local pass, nkey, stopped, seed = 0, 0, false, auto or 1
local function rnd() seed = (seed * 1103515245 + 12345) & 0x7fffffff; return seed >> 16 end
local function finish(why)
    if stopped then return end
    stopped = true
    out:write(why, "\n"); out:close(); m:exit()
end

local wander = 0
local function player(bat)
    local x, y = nil, -1
    local bx, bw = mem:read_u8(bat + 2), mem:read_u8(bat + 12)
    for _, b in ipairs { 0x9ad0, 0x9ae6, 0x9afc } do
        if mem:read_u8(b) == 2 and mem:read_u8(b + 4) > y then x, y = mem:read_u8(b + 2), mem:read_u8(b + 4) end
    end
    if mem:read_u8(0x9b80) == 4 and y < 120 then x = mem:read_u8(0x9b82) + 4 end
    local r = rnd()
    if r % 40 == 0 then wander = r // 64 % 25 - 12 end
    local k = (r % 16 == 0) and 0x10 or 0
    if not x then return k end
    local c = bx + bw // 2 + wander
    if x > c + 3 then k = k | 1 elseif x < c - 5 then k = k | 2 end
    return k
end

local function pass_start()
    if stopped then return end
    local map = mem:read_u8(0x9789) | mem:read_u8(0x978a) << 8
    local t = { "P", tostring(pass), string.format("%.7f", m.time:as_double()), tostring(nkey) }
    for _, r in ipairs(RANGES) do t[#t + 1] = hex(r[1], r[2]) end
    t[#t + 1] = hex(map, map + 179)
    out:write(table.concat(t, " "), "\n")
    for _, p in ipairs(pokes[pass] or {}) do mem:write_u8(p[1], p[2]) end
    if snaps[pass] then m.video:snapshot() end
    pass = pass + 1
    if pass > PASSES then finish("DONE") end
end

local function start()
    for i = 0, 6911 do mem:write_u8(0x4000 + i, tape:byte(70 + i)) end
    for i = 0, SIZE - 1 do mem:write_u8(BASE + i, tape:byte(AT + 1 + i)) end
    put(0xb7e5, mode)
    put(0xb9f2, 0, 0, 0)                                            -- no menu
    put(0xba1a, 0xcd, 0x10, 0xcf, 0, 0, 0, 0, 0, 0, 0)              -- the first round
    put(0xcf10, 0x3e, round % 15, 0x32, 0xea, 0xb7, 0x32, 0xeb, 0xb7, 0xaf, 0x32, 0xe6, 0xb7, 0xc9)
    put(0xbd6f, 0, 0, 0)                                            -- no names for high scores
    put(0xbd7f, 0, 0, 0)
    put(0xa161, 0x3a, 0x00, 0xcf, 0x32, 0xd9, 0x8e, 0xc9)           -- the keys: LD A,(CF00) / LD (8ED9),A / RET
    put(0xa19e, 0x3a, 0x01, 0xcf, 0x32, 0xd9, 0x8e, 0xc9)
    local function key(bat)
        return function()
            nkey = nkey + 1
            local v = auto and player(bat) or keys[nkey] or 0
            if auto then out:write("K ", v, "\n") end
            return v
        end
    end
    key1 = mem:install_read_tap(0xcf00, 0xcf00, "k1", key(0x9b54))
    key2 = mem:install_read_tap(0xcf01, 0xcf01, "k2", key(0x9b3e))
    random = mem:install_read_tap(0x8000, 0x9fff, "random", function(a)
        local pc = cpu.state["CURPC"].value
        if pc == 0x8ebb or pc == 0x8ec5 then return tape:byte(a - BASE + AT + 1) end
    end)
    passes = mem:install_write_tap(0x5cdc, 0x5cdc, "pass", function(_, v) if v == 0 then pass_start() end end)
    lives = mem:install_write_tap(0xb7e8, 0xb7e8, "lives", function(_, v) if not stopped then out:write("L ", v, " ", string.format("%.7f", m.time:as_double()), "\n") end end)
    -- the time when the sounds of a pass start
    sound_at = mem:install_write_tap(0xb7e7, 0xb7e7, "sounds", function() if not stopped then out:write(string.format("S %.7f %02x\n", m.time:as_double(), mem:read_u8(0x5cd8))) end end)
    -- With BATTY_SOUND: the times when the speaker goes on and off
    if os.getenv("BATTY_SOUND") then
        speaker = cpu.spaces["io"]:install_write_tap(0, 0xffff, "speaker", function(a, v)
            if a & 1 == 0 and not stopped then out:write(string.format("O %d %.8f\n", v >> 4 & 1, m.time:as_double())) end
        end)
    end
    cpu.state["SP"].value = 0x6000
    cpu.state["IY"].value = 0x5c3a
    cpu.state["PC"].value = 0x6800
end

local frames, last, last_frame = 0, 0, 0
ticks = emu.add_machine_frame_notifier(function()
    frames = frames + 1
    if pass ~= last then last, last_frame = pass, frames end
    if frames == 100 then start(); last_frame = frames end
    if frames > 100 and frames - last_frame > 1500 then finish("STOPPED " .. string.format("%04x", cpu.state["PC"].value)) end
end)
