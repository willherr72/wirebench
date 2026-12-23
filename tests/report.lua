-- Run the event and component scripts in distinct Lua environments. Only
-- components[] crosses the boundary. Emit the actual event script's bytes.
local dir = arg[0]:match("^(.*[/])") or "./"
local component = dofile(dir .. "fixture.lua")
local scripts = dir .. "../standalone/"
local mode = arg[1] or "good"
local shared, labels = {}, {}
local measure = component(scripts .. "WBCOIL.CMP", false, shared, labels)
local cable, writes = 0, 0
local function configure(port, params)
    assert(port == "com1" and params == "115200:8n1")
    if mode == "setup-failure" then return -1001 end
end
local function send(port, line)
    assert(port == "com1" and type(line) == "string")
    writes = writes + 1
    if mode == "short-write" and writes == 3 then
        io.write(line:sub(1, 4))
        return 4, -999
    end
    io.write(line)
    return #line
end
local env = {
    tonumber=tonumber, type=type, strlen=string.len, mod=math.fmod, format=string.format,
    ascii=function(s, i) return tostring(string.byte(s, i)) end,
    components=shared, WriteToSerial=send, SetSerialParams=configure,
    GetCableStatus=function() return cable end,
    GetSystemInfoAsText=function(n) assert(n == 1) return "SIMULATE" end,
    GetWirelistInfoAsText=function(n) assert(n == 16) return "DEMO" end,
}
if mode == "no-shared" then env.components = nil end
local event = assert(loadfile(scripts .. "WBREAD.LUA"))
setfenv(event, env)
event()
local notify = env.DoOnTestEvent
notify(1)
notify(2)
local count = 0
for line in io.lines() do
    local a,b,spec,pct,settle = line:match("^(%S+)%s+(%S+)%s+(%S+)%s+(%S+)%s+(%S+)$")
    assert(a and b and spec and pct and settle)
    count = count + 1
    local ohms = spec == "INF" and 900000 or tonumber(spec)
    -- Demonstrate that data comes from the measurement, not the nominal spec.
    if mode == "offset" and spec ~= "INF" and tonumber(pct) >= 1 then ohms = ohms * .995 end
    local fault = nil
    if count == 1 then
        if mode == "bad" or mode == "conflict" then ohms = (spec == "INF" and 1 or 900000) end
        if mode == "fault" then fault = "zero" end
    end
    if count % 2 == 0 then
        -- Do not rely on an assumed offset between J1 and J2 on the host.
        labels[17], labels[101] = a, b
        a, b = 17, 101
    end
    local before = writes
    local value, err = measure(a,b,spec,tonumber(pct),tonumber(settle),ohms,fault)
    if err then cable = -99 end
    assert(writes == before, "serial write in the measurement path")
    if shared[1] == "WB1" then
        assert(type(shared[count+2]) == "string" and shared[2] == tostring(count))
    end
end
if mode == "other-failure" then cable = -99 end
if mode == "conflict" then cable = 0 end
if mode == "lost-row" then shared[4] = nil end
if mode == "restart" then
    notify(2)
    assert(shared[2] == "0" and shared[3] == nil)
end
notify(3)
local total = writes
notify(3)
assert(total == writes and next(shared) == nil, "stale component data")
