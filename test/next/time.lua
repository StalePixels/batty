-- The harness's probe of frames.py: how long each picture takes, in video lines.
-- BATTY_MAP the link map, BATTY_OUT the file to write, BATTY_WORST=1 holds the
-- busiest scene that the rules allow. With BATTY_VIEW, view.py's folder, it also
-- saves the state, sprite memory and Layer 2 of some pictures, and each pass
-- takes one frame, so that every thing is at its own place.
PINESY = ...
local m = manager.machine
local cpu = m.devices[":maincpu"]
local mem = cpu.spaces["program"]
local at = {}
for l in io.lines(os.getenv("BATTY_MAP")) do
    local n, a = l:match("^_([%w_]+)%s+= %$(%x+) ;")
    if n then at[n] = tonumber(a, 16) end
end
local out = assert(io.open(os.getenv("BATTY_OUT"), "w"))
local worst = os.getenv("BATTY_WORST") == "1"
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
local frame_t, ready_t, frames, missed, pictures = 0, nil, 0, 0, 0
local function now() return m.time:as_double() end
local function b(n, v) mem:write_u8(at.things + n, v) end
local held = 0
T.f = emu.add_machine_frame_notifier(function()
    if T.set or now() < 12 then return end
    T.set = true
    -- frame() adds one to ticks at each interrupt
    T.tick = mem:install_write_tap(at.ticks, at.ticks, "tick", function()
        if not T.play then return end
        frames = frames + 1
        if ready_t then pictures = pictures + 1 else missed = missed + 1; out:write(string.format("MISS %.5f\n", now())) end
        if ready_t and frame_t > 0 then out:write(string.format("F %.5f\n", ready_t - frame_t)) end
        frame_t, ready_t = now(), nil
    end)
    -- the first round, BATTY_ROUND
    local first = tonumber(os.getenv("BATTY_ROUND") or 0)
    T.start = mem:install_write_tap(at.serve_x, at.serve_x, "start", function(_, v) if v == 0xC0 then T.new = 2 end end)
    T.level = mem:install_write_tap(at.now + 2, at.now + 3, "level", function()
        if T.new and T.new > 0 then T.new = T.new - 1; return first end
    end)
    T.ready = mem:install_write_tap(at.sprites_ready, at.sprites_ready, "ready", function(_, v) if v == 1 then ready_t = now() end end)
    T.pass = mem:install_write_tap(at.balls_seen, at.balls_seen, "pass", function(_, v)
        if v ~= 0 then return end
        T.play = true
        if not worst then return end
        held = held + 1
        -- three balls, two shots, two bats, a prize, an alien; in double play
        local function thing(n, t) for i, v in pairs(t) do b(n * 22 + i, v) end end
        for n = 0, 2 do
            if mem:read_u8(at.things + n * 22) == 0 or mem:read_u8(at.things + n * 22 + 4) > 150 then
                thing(n, { [0] = 2, [2] = 40 + 60 * n, [4] = 60 + 20 * n, [6] = 52, [7] = 5, [12] = 8, [13] = 7, [20] = 0 })
            end
        end
        mem:write_u8(at.balls_n, 3)
        for n = 3, 4 do if mem:read_u8(at.things + n * 22) == 0 then
            thing(n, { [0] = 5, [1] = 0, [2] = 30 + 100 * n % 200, [4] = 0xAC, [8] = 1, [9] = 8, [12] = 4, [13] = 8, [17] = 0, [21] = 0 }) end end
        if mem:read_u8(at.things + 8 * 22) == 0 then
            thing(8, { [0] = 4, [1] = held // 60 % 10, [2] = 100, [4] = 40, [8] = 3, [9] = 15, [12] = 16, [13] = 8, [20] = held // 60 % 10 }) end
        if mem:read_u8(at.things + 9 * 22) == 0 then
            thing(9, { [0] = 8, [1] = 0, [2] = 120, [4] = 20, [6] = 16, [7] = 1, [8] = 3, [9] = 14, [12] = 24, [13] = 16, [18] = 0x60, [19] = 0x90, [20] = 16 }) end
        mem:write_u8(at.now, 3)
    end)
end)
local view = os.getenv("BATTY_VIEW")
if view then
    local saved, taken, wait, ram = nil, 0, 0, nil
    local function item(name) return emu.item(m.devices[":sprites"].items["0/:sprites:" .. name]) end
    local function hex(a, n) local t = {} for i = 0, n - 1 do t[#t + 1] = string.format("%02x", mem:read_u8(a + i)) end return table.concat(t) end
    T.v = emu.add_machine_frame_notifier(function()
        if T.view or now() < 12 then return end
        T.view = true
        T.one = mem:install_write_tap(at.pass_time, at.pass_time + 1, "one", function(a, _) return a == at.pass_time and 0 or 1 end)
        T.v1 = mem:install_write_tap(at.sprites_ready, at.sprites_ready, "v1", function(_, v)
            if v ~= 1 or not T.play then return end
            if saved and saved.sprites then
                -- Layer 2 of the picture before this one is complete now
                local f = io.open(string.format("%s/%02d.txt", view, taken), "w")
                f:write(saved.state, "\n", saved.sprites, "\n"); f:close()
                f = io.open(string.format("%s/%02d.bin", view, taken), "wb")
                for _, b in ipairs { 9, 12 } do f:write(PINESY.ram_read(0x40000 + b * 0x4000, 0xC000)) end
                f:close()
                taken, saved, wait = taken + 1, nil, 0
            end
            wait = wait + 1
            if not saved and wait > 30 and taken < 16 then
                saved = { state = table.concat({ hex(at.things, 242), hex(at.cells, 180), hex(at.now, 8), hex(at.other, 8), hex(at.magnets, 12),
                    hex(at.magnets_n, 1), hex(at.shines, 10), hex(at.mode, 1), hex(at.best, 3) }, " ") }
            end
        end)
        T.v2 = mem:install_write_tap(at.ticks, at.ticks, "v2", function()
            if not saved or saved.sprites then return end
            local a, p, t = item("attr_ram"), item("pattern_ram"), {}
            for i = 0, a.count - 1 do t[#t + 1] = string.format("%02x", a:read(i)) end
            t[#t + 1] = " "
            for i = 0, p.count - 1 do t[#t + 1] = string.format("%02x", p:read(i)) end
            saved.sprites = table.concat(t)
        end)
    end)
end
T.stop = emu.add_machine_stop_notifier(function()
    out:write(string.format("END frames %d pictures %d missed %d\n", frames, pictures, missed)); out:close()
end)
