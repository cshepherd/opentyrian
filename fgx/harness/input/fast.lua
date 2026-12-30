-- after the ROM's start: the accelerator takes no notice of what the program touches
local d = manager.machine.devices[":"]
for k, v in pairs(d.items) do if k:find("accel") then print("fast.lua: " .. k) end end
local id = d.items["0/m_accel_present"] or d.items["m_accel_present"]
if id then emu.item(id):write(0, 0) print("fast.lua: off") end
