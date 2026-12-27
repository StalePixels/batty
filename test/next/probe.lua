-- The harness's probe of lockstep.py: gives the program on the Next the keys and
-- the random numbers of a list, and writes its state at each pass.
--   BATTY_MAP   the link map      BATTY_KEYS  the original's log, for its keys
--   BATTY_LIST  the list          BATTY_OUT   the file to write
local m = manager.machine
local cpu = m.devices[":maincpu"]
local mem = cpu.spaces["program"]
local at = {}
for l in io.lines(os.getenv("BATTY_MAP")) do
    local n, a = l:match("^_([%w_]+)%s+= %$(%x+) ;")
    if n then at[n] = tonumber(a, 16) end
end
local mode, round, keys = 0, 0, {}
for l in io.lines(os.getenv("BATTY_LIST")) do
    mode = tonumber(l:match("^mode (%d+)")) or mode
    round = tonumber(l:match("^round (%d+)")) or round
end
for l in io.lines(os.getenv("BATTY_KEYS")) do
    local k = l:match("^K (%d+)")
    if k then keys[#keys + 1] = tonumber(k) end
end
local out = assert(io.open(os.getenv("BATTY_OUT"), "w"))
local PARTS = { { "things", 242 }, { "cells", 180 }, { "now", 8 }, { "other", 8 }, { "magnets", 12 }, { "sounds", 15 }, { "shines", 10 },
    { "pulls", 12 }, { "clock_", 2 }, { "random_", 2 }, { "random_at", 2 }, { "balls_n", 1 }, { "change", 1 }, { "gun_side", 1 } }
local pass, nkey, turn, started = 0, 0, 9, false
local function word(a, v) mem:write_u8(a, v & 255); mem:write_u8(a + 1, v >> 8) end

-- With BATTY_60 the video runs at 60 Hz: NextReg 5, bit 2.
if os.getenv("BATTY_60") == "1" then
    local io_space = cpu.spaces["io"]
    local n = 0
    SIXTY = emu.add_machine_frame_notifier(function()
        n = n + 1
        if n ~= 370 then return end         -- NextZXOS is up, the program is not
        io_space:write_u8(0x243b, 5)
        io_space:write_u8(0x253b, io_space:read_u8(0x253b) | 4)
    end)
end
T = {}
local frames = 0
T.frame = emu.add_machine_frame_notifier(function()
    frames = frames + 1
    if T.set or m.time:as_double() < 12 then return end
    T.set = true
    -- game_new writes this value here, once for each game
    T.start = mem:install_write_tap(at.serve_x, at.serve_x, "start", function(_, v)
        if v == 0xC0 and not started then
            started = true
            mem:write_u8(at.mode, mode)
            word(at.random_, 0x8E17); word(at.random_at, 0x8000); word(at.clock_, 0)
            mem:write_u8(at.keys, 6)
        end
    end)
    T.level = mem:install_write_tap(at.now + 2, at.now + 3, "level", function(_, v)
        if started and pass == 0 and not T.placed then
            T.n = (T.n or 0) + 1
            if T.n == 2 then T.placed = true end
            return round
        end
    end)
    T.pass = mem:install_write_tap(at.balls_seen, at.balls_seen, "pass", function(_, v)
        if v ~= 0 or not started then return end
        local t = {}
        -- With BATTY_SOUND: the levels that the pass before this one made
        if os.getenv("BATTY_SOUND") then
            local to, w = mem:read_u8(at.wave_in) | mem:read_u8(at.wave_in + 1) << 8, {}
            while T.from and T.from ~= to do
                w[#w + 1] = string.format("%02x", mem:read_u8(at.wave + T.from))
                T.from = (T.from + 1) & 1023
            end
            T.from = to
            if #w > 0 then out:write("W ", pass - 1, " ", table.concat(w), "\n") end
        end
        for _, p in ipairs(PARTS) do
            for i = 0, p[2] - 1 do t[#t + 1] = string.format("%02x", mem:read_u8(at[p[1]] + i)) end
        end
        out:write("N ", pass, " ", table.concat(t), string.format(" %.6f\n", m.time:as_double()))
        out:flush()
        pass, turn = pass + 1, 0
    end)
    T.keys = mem:install_write_tap(at.keys, at.keys, "keys", function(_, v)
        if turn > 1 or (turn == 1 and mode ~= 2) then return end
        turn = turn + 1
        nkey = nkey + 1
        T.k = keys[nkey] or 0
        return T.k
    end)
    T.keys2 = mem:install_write_tap(at.keys2, at.keys2, "keys2", function(_, v)
        if turn == 1 and mode == 2 then return keys[nkey + 1] or 0 end
        if turn == 2 then return T.k end
    end)
end)
