-- Surreal Live mode. Sets Surreal's settings at console priority, reads them back and reports.
-- Written by Surreal (Rust preview); it replaces this file on every Apply. Remove it from Surreal (Verify > Live mode).
local function moddir()
    local src = (debug.getinfo(1, "S").source or ""):gsub("^@", "")
    local d, sep = src:match("^(.*)([\\/])[Ss]cripts[\\/][^\\/]*$")
    if d then return d .. sep end
    return "ue4ss\\Mods\\{MOD}\\"
end
local DIR = moddir()
local CAPS = { "r.RayTracing", "r.DynamicGlobalIlluminationMethod", "r.ReflectionMethod", "r.Lumen.HardwareRayTracing",
               "r.Nanite.ProjectEnabled", "r.Shadow.Virtual.Enable" }
local items, ours, caps_lines = {}, {}, {}
local KSL, can_read, probed, first_done = nil, nil, false, false

local function load_list()
    local f = io.open(DIR .. "list.txt", "r")
    if not f then return end
    for line in f:lines() do
        local kind, name, value = line:match("^(%a)\t([^\t]+)\t(.*)$")
        if (kind == "S" or kind == "V") and name then
            items[#items + 1] = { kind = kind, name = name, value = value, tries = 0 }
            ours[name:lower()] = true
        end
    end
    f:close()
end
local function ksl()
    if KSL and KSL:IsValid() then return KSL end
    KSL = StaticFindObject("/Script/Engine.Default__KismetSystemLibrary")
    if KSL and KSL:IsValid() then return KSL end
    return nil
end
local function ctx()
    local pc = FindFirstOf("PlayerController")
    if pc and pc:IsValid() then return pc end
    return nil
end
local function read(name)
    local k = ksl()
    if not k then return nil end
    local ok, v = pcall(function() return k:GetConsoleVariableFloatValue(name) end)
    if ok and type(v) == "number" then can_read = true; return v end
    can_read = false
    return nil
end
local function num(v)
    if v == nil then return nil end
    local l = tostring(v):lower()
    if l == "true" then return 1 elseif l == "false" then return 0 end
    return tonumber(v)
end
local function same(a, b) return a ~= nil and b ~= nil and math.abs(a - b) <= 0.001 * math.max(1, math.abs(b)) end
local function exec(cmd)
    local k, c = ksl(), ctx()
    if not k or not c then return false end
    return pcall(function() k:ExecuteConsoleCommand(c, cmd, c) end)
end
local function version()
    local ok, ma = pcall(function() return UnrealVersion.GetMajor() end)
    local ok2, mi = pcall(function() return UnrealVersion.GetMinor() end)
    if ok and ok2 and ma then return tostring(ma) .. "." .. tostring(mi) end
    return ""
end
local function write_report(lines)
    local f = io.open(DIR .. "report.txt", "w")
    if not f then return end
    f:write("T\t" .. os.time() .. "\n")
    f:write("E\t" .. version() .. "\n")
    f:write("B\t" .. ((can_read == true) and "1" or "0") .. "\n")
    for _, l in ipairs(caps_lines) do f:write(l .. "\n") end
    for _, l in ipairs(lines) do f:write(l .. "\n") end
    f:close()
end
local function probe()
    if probed then return end
    probed = true
    for _, n in ipairs(CAPS) do
        local v = read(n)
        if v ~= nil then caps_lines[#caps_lines + 1] = "C\t" .. n .. "\t" .. string.format("%g", v) .. "\t" .. (ours[n:lower()] and "ours" or "") end
    end
end
local function pass()
    if not ctx() or not ksl() then return end
    local first = not first_done
    first_done = true
    probe()
    local lines = {}
    for _, it in ipairs(items) do
        local want = num(it.value)
        local got = read(it.name)
        if first then it.before = got end
        if it.kind == "S" and want ~= nil and not same(got, want) and it.tries < 5 then
            exec(it.name .. " " .. it.value)
            it.tries = it.tries + 1
            if not first then it.reasserted = true end
            got = read(it.name)
        end
        local st
        if can_read ~= true or want == nil then st = "noread"
        elseif same(got, want) then st = it.reasserted and "reasserted" or "ok"
        elseif got == 0 and (it.before == nil or it.before == 0) then st = "absent"
        elseif it.kind == "V" then st = "startup"
        else st = "diff" end
        lines[#lines + 1] = "R\t" .. it.name .. "\t" .. it.value .. "\t" .. (got ~= nil and string.format("%g", got) or "") .. "\t" .. st
    end
    write_report(lines)
end

load_list()
print("[Surreal] Live mode loaded with " .. #items .. " settings\n")
NotifyOnNewObject("/Script/Engine.PlayerController", function()
    ExecuteWithDelay(3000, function() ExecuteInGameThread(function() pcall(pass) end) end)
end)
LoopAsync(10000, function()
    ExecuteInGameThread(function() pcall(pass) end)
    return false
end)
