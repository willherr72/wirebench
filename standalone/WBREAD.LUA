-- Wirebench prototype. Attach as TestEvents alongside WBCOIL.CMP on a
-- dedicated LV-only standalone wirelist. Use a dedicated serial port.
-- No test initiation, measurement operations, CTL, SPC or filesystem writes.
wbReadPort = "com1"
wbReadRun = 0
wbReadActive = nil

function wbReadClear()
    if components ~= nil then
        if components[1] == "WB1" or components[1] == "WB1_OVERFLOW" then
            local count = tonumber(components[2] or "") or 0
            if count > 625 then count = 625 end
            while count > 0 do
                components[count + 2] = nil
                count = count - 1
            end
            components[2] = nil
            components[1] = nil
        end
    end
    wbReadActive = nil
end

-- Fletcher-16 covers the ASCII payload. A lost or short write stops the
-- batch without an END marker. This detects line noise, not replay.
function wbReadSend(payload)
    local a, b, i = 0, 0, 1
    local n = strlen(payload)
    if n > 240 then return nil end
    while i <= n do
        local c = tonumber(ascii(payload, i))
        if c < 32 or c > 126 then return nil end
        a = mod(a + c, 255)
        b = mod(b + a, 255)
        i = i + 1
    end
    local line = payload .. format("|%i\r\n", b * 256 + a)
    local sent, err = WriteToSerial(wbReadPort, line)
    if err ~= nil or sent ~= strlen(line) then return nil end
    return 1
end

function wbReadStart()
    wbReadClear()
    if SetSerialParams == nil or WriteToSerial == nil then return end
    local result, err = SetSerialParams(wbReadPort, "115200:8n1")
    if err ~= nil or (type(result) == "number" and result < 0) then return end
    local tester, signature = "-", "-"
    if GetSystemInfoAsText ~= nil then tester = GetSystemInfoAsText(1) or "-" end
    if GetWirelistInfoAsText ~= nil then signature = GetWirelistInfoAsText(16) or "-" end
    wbReadRun = wbReadRun + 1
    local run = format("%i", wbReadRun)
    if wbReadSend("WB1|BEGIN|" .. run .. "|" .. tester .. "|" .. signature) == nil then return end
    if components == nil then
        wbReadSend("WB1|ABORT|" .. run .. "|No shared components table")
        return
    end
    if components[1] ~= nil or components[2] ~= nil then
        wbReadSend("WB1|ABORT|" .. run .. "|Shared component storage in use")
        return
    end
    components[1] = "WB1"
    components[2] = "0"
    wbReadActive = run
end

function wbReadFinish()
    if wbReadActive == nil then return end
    local count = tonumber(components[2] or "")
    if components[1] ~= "WB1" or count == nil or count > 625 or count < 1 then
        wbReadSend("WB1|ABORT|" .. wbReadActive .. "|Check shared component storage and script binding")
        return
    end
    local cable = nil
    if GetCableStatus ~= nil then cable = GetCableStatus() end
    if cable ~= 0 and cable ~= -99 then
        wbReadSend("WB1|ABORT|" .. wbReadActive .. "|Unknown cable status")
        return
    end
    local i = 1
    while i <= count do
        local row = components[i + 2]
        if row == nil or wbReadSend("WB1|ROW|" .. wbReadActive .. "|" .. row) == nil then return end
        i = i + 1
    end
    wbReadSend("WB1|END|" .. wbReadActive .. format("|%i|%i", count, cable))
end

function DoOnTestEvent(event)
    if event == 1 then
        wbReadClear()
    elseif event == 2 then
        wbReadStart()
    elseif event == 3 then
        wbReadFinish()
        wbReadClear()
    end
end
