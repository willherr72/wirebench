local component = dofile(arg[0]:gsub("coils.lua$", "fixture.lua"))
local test = component(arg[1], false)
local original = arg[2] and component(arg[2], true)
local function near(x, y)
    return math.abs(x - y) < 1e-8
end
local count = 0
local comparisons = 0
for line in io.lines() do
    local a, b, spec, pct, settle = line:match("^(%S+)%s+(%S+)%s+(%S+)%s+(%S+)%s+(%S+)$")
    local target = spec ~= "INF" and tonumber(spec)
    pct, settle = tonumber(pct), tonumber(settle)
    assert(a and b and pct and settle, line)
    local good = target or 900000
    local bad = target and 900000 or 100
    for _, ohms in ipairs({good, bad}) do
        local v, err, ranges, n = test(a,b,spec,pct,settle,ohms)
        assert(near(v, ohms) and n > 0 and ((ohms == good) == (err == nil)), line)
        if original then
            local r, re, rr, rn = original(a,b,spec,pct,settle,ohms)
            assert(near(v, r) and ((err == nil) == (re == nil)) and ranges == rr and n == rn, line)
            comparisons = comparisons + 1
        end
    end
    count = count + 1
end
assert(count > 0)
local function trial(spec, ohms, pass, fault)
    local v, err, ranges, n = test("J1-001", "J2-002", spec, 10, 0.03, ohms, fault)
    assert((err == nil) == pass, spec .. " " .. ohms .. " " .. tostring(fault))
    return v, n
end
for _, token in ipairs({"#INF", "INF", "inf"}) do
    trial(token, 680000, false)
    trial(token, 680001, true)
end
trial("100", 90, true)
trial("100", 110, true)
trial("100", 89.9, false)
trial("100", 110.1, false)
trial("5", 700000, false)
trial("bad", 23, false)
local _, retries = trial("5", 1000, false)
assert(retries == 2)
for _, fault in ipairs({"zero","source","sink","range","current","voltage","nan","reset"}) do
    assert(trial("INF", 900000, false, fault) == -1)
end
print(count .. " pairs, " .. comparisons .. " reference comparisons, boundary and fault checks passed")
