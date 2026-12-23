-- Host Lua 5.1. Stub only the Cirris primitives used by the scripts.
-- Inputs are tab-separated cases from coils.py. No serial port is opened.
local currents = {3e-6, 12e-6, 30e-6, 110e-6, 376e-6, .002, .006}
local function component(path, reference, shared, labels)
    local f = assert(io.open(path, "r"))
    local text = f:read("*a"):gsub("%$debug", "")
    f:close()
    local env = {abs=math.abs, tonumber=tonumber, format=string.format}
    if reference then env.math = math end
    env.components, env.type = shared, type
    env.GetPinLabel = function(number, useDefault)
        assert(useDefault == 1)
        return assert(labels[number])
    end
    local run = assert(loadstring(text, path))
    setfenv(run, env)
    run()
    assert(env.cmpCoilRes and env.cmpCoilRes.test)
    return function(a, b, spec, pct, settle, ohms, fault)
        local source, sink, current, delay
        local ranges, delays, resets = {}, {}, 0
        env.Delay = function(t)
            assert(current and t == settle)
            delay = t
            table.insert(delays, t)
        end
        env.LowLevelCmd = function(op, x, y)
            if op == 8 or op == 9 then
                source, sink, current, delay = nil, nil, nil, nil
                resets = resets + 1
                if fault == "reset" and resets == 3 then return 0, 5 end
                return 1
            elseif op == 3 then
                assert(x == a and y == 1 and (reference or not current))
                if fault == "source" then return 0, 1 end
                source = x
                return 1
            elseif op == 1 then
                assert(x == b and y == 1)
                if fault == "sink" then return 0, 1 end
                sink = x
                return 1
            elseif op == 5 then
                current = currents[x] or 0
                if fault == "range" then return 0, 4 end
                if source then
                    if fault == "zero" then return 0 end
                    if fault == "current" then return 0, 4 end
                    if not reference then assert(sink and delay == nil) end
                end
                return current
            elseif op == 6 then
                assert(x == source and y == sink and current and delay == settle)
                table.insert(ranges, current)
                if fault == "voltage" then return 0, 1 end
                if fault == "nan" then return 0/0 end
                -- Limit the simulated input on an over-range read to exercise retries.
                return math.min(ohms * current, 3.7)
            end
            error("Unexpected hardware operation " .. op)
        end
        local value, err = env.cmpCoilRes.test(a, b, spec, pct, settle)
        if not reference then assert(not (source or sink or current), "missing reset") end
        return value, err, table.concat(ranges, ","), #delays
    end
end

return component
