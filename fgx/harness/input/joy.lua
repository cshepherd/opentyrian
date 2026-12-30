-- JOY=file: a game controller on the card's USB port, as FGX's mouse.mod has it from the card.
-- Lines "seconds unit buttons(hex) lx ly seconds-held"; "seconds unit in|out" plugs it in and out.
-- And fast.lua's: the accelerator takes no notice of what the program touches.
local m = manager.machine
local d = m.devices[":"]
emu.item(d.items["0/m_accel_present"]):write(0, 0)
local mem = m.devices[":maincpu"].spaces["program"]
local plug, press, pads, was = {}, {}, nil, { [0] = 0, 0 }
for l in io.lines(os.getenv("JOY")) do
	local t, u, w = l:match("^(%S+) (%d) (%a+)$")
	if t and (w == "in" or w == "out") then table.insert(plug, { tonumber(t), tonumber(u), w == "in" })
	else
		local a, b, c, x, y, h = l:match("^(%S+) (%d) (%x+) (%S+) (%S+) (%S+)")
		if a then table.insert(press, { tonumber(a), tonumber(b), tonumber(c, 16), tonumber(x), tonumber(y), tonumber(h) }) end
	end
end
local function find()
	for b = 2, 127 do
		local s = mem:read_range(b * 65536, b * 65536 + 65535, 8)
		local i = 1
		while true do
			i = s:find("VTDR", i, true)
			if not i then break end
			local ops = s:byte(i + 6) + 256 * s:byte(i + 7)
			local o = i + ops + 12
			if ops < 64 and o + 1 <= #s then
				local p = s:byte(o) + 256 * s:byte(o + 1)
				local kind = s:byte(i + 4)
				print(string.format("joy.lua: VTDR %02x:%04x kind %d ops %d pads %04x", b, i - 1, kind, ops, p))
				if kind == tonumber(os.getenv("VTMOUSE") or "-1") then return b * 65536 + p end
			end
			i = i + 4
		end
	end
end
local tries = 0
emu.register_frame_done(function()
	local now = m.time:as_double()
	if not pads then
		tries = tries + 1
		if tries % 60 == 1 and tries < 600 then pads = find(); if pads then print(string.format("joy.lua: pads at %06x", pads)) end end
		return
	end
	for u = 0, 1 do
		local there = false
		for _, p in ipairs(plug) do if p[2] == u and now >= p[1] then there = p[3] end end
		local a = pads + 32 * u
		if there then
			local b, x, y = 0, 0, 0
			for _, p in ipairs(press) do
				if p[2] == u and now >= p[1] and now < p[1] + p[6] then b = b | p[3]; if p[4] ~= 0 then x = p[4] end; if p[5] ~= 0 then y = p[5] end end
			end
			local new = b & ~was[u] & 0xffff
			was[u] = b
			local pr = mem:read_u16(a + 16) | new
			mem:write_u8(a, 3); mem:write_u8(a + 1, 0x80 + 0x20 + u)
			mem:write_u16(a + 2, b)
			mem:write_u8(a + 4, x & 255); mem:write_u8(a + 5, y & 255); mem:write_u8(a + 6, 0); mem:write_u8(a + 7, 0)
			mem:write_u16(a + 16, pr); mem:write_u16(a + 18, 240)
		end
	end
end, "joy")
