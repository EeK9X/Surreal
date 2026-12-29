# Runs Surreal's Live mode Lua mod (embedded in src/live.cpp) against a mock of the UE4SS API and checks its report.
# Needs: pip install lupa
import os, re, sys, tempfile
from lupa import LuaRuntime

src = open(os.path.join(os.path.dirname(__file__), "..", "src", "live.cpp"), encoding="utf-8").read()
lua_code = re.search(r'R"LUA\((.*?)\)LUA"', src, re.S).group(1)
d = tempfile.mkdtemp()
mod = os.path.join(d, "Mods", "SurrealLive")
os.makedirs(os.path.join(mod, "Scripts"))
main = os.path.join(mod, "Scripts", "main.lua")
open(main, "w").write(lua_code)
open(os.path.join(mod, "list.txt"), "w").write(
    "# header\nS\tr.SceneColorFringeQuality\t0\nS\tr.Tonemapper.Sharpen\t0.5\nS\tr.Fake.Absent\t1\nS\tr.Cheat.Locked\t1\n"
    "V\tRHI.MaximumFrameLatency\t1\nS\tr.Lumen.HardwareRayTracing\t1\nS\tr.Bool.Thing\tTrue\n")
fails = 0
def check(cond, what):
    global fails
    print(("PASS " if cond else "FAIL ") + what)
    if not cond: fails += 1

lua = LuaRuntime(unpack_returned_tuples=True)
lua.execute(r'''
cvars = { ["r.SceneColorFringeQuality"]=1, ["r.Tonemapper.Sharpen"]=0, ["r.Cheat.Locked"]=0, ["RHI.MaximumFrameLatency"]=3,
          ["r.Lumen.HardwareRayTracing"]=1, ["r.RayTracing"]=1, ["r.DynamicGlobalIlluminationMethod"]=1, ["r.ReflectionMethod"]=1,
          ["r.Nanite.ProjectEnabled"]=1, ["r.Shadow.Virtual.Enable"]=0, ["r.GenerateMeshDistanceFields"]=1, ["r.Bool.Thing"]=0 }
executed = {}
KSL = { IsValid=function(self) return true end,
        GetConsoleVariableFloatValue=function(self, n) return cvars[n] or 0 end,
        ExecuteConsoleCommand=function(self, ctx, cmd, pc)
            executed[#executed+1] = cmd
            local n, v = cmd:match("^(%S+)%s+(.+)$")
            if n == "r.Cheat.Locked" or cvars[n] == nil then return end
            local l = v:lower(); cvars[n] = (l == "true" and 1) or (l == "false" and 0) or tonumber(v)
        end }
PC = { IsValid=function(self) return true end }
function StaticFindObject(p) return KSL end
function FindFirstOf(c) return PC end
notify = nil; loop = nil
function NotifyOnNewObject(c, f) notify = f end
function ExecuteWithDelay(ms, f) f() end
function ExecuteInGameThread(f) f() end
function LoopAsync(ms, f) loop = f end
UnrealVersion = { GetMajor=function() return 5 end, GetMinor=function() return 3 end }
''')
lua.globals().dofile(main)
g = lua.globals()
check(g.notify is not None and g.loop is not None, "mod registers its hooks")
g.notify(None)
rep = open(os.path.join(mod, "report.txt")).read().splitlines()
rows = {l.split("\t")[1]: l.split("\t") for l in rep if l.startswith("R\t")}
caps = {l.split("\t")[1]: l.split("\t") for l in rep if l.startswith("C\t")}
check("E\t5.3" in rep and "B\t1" in rep, "reports engine version and readback")
check(rows["r.SceneColorFringeQuality"][4] == "ok" and rows["r.SceneColorFringeQuality"][3] == "0", "sets a value and confirms it")
check(rows["r.Tonemapper.Sharpen"][4] == "ok", "float value confirmed")
check(rows["r.Fake.Absent"][4] == "absent", "missing setting reported as not in this game")
check(rows["r.Cheat.Locked"][4] == "absent", "setting that won't change from 0 reported as absent/blocked")
check(rows["RHI.MaximumFrameLatency"][4] == "startup" and not any(c.startswith("RHI.") for c in g.executed.values()), "startup-only value verified, never set")
check(rows["r.Bool.Thing"][4] == "ok", "True/False values handled")
check(caps["r.RayTracing"][2] == "1" and caps["r.Lumen.HardwareRayTracing"][3] == "ours", "capability probe, flags values Surreal itself sets")
n_exec = len(list(g.executed.values()))
g.cvars["r.SceneColorFringeQuality"] = 1   # the game changes it back
g.loop()
rep = open(os.path.join(mod, "report.txt")).read().splitlines()
rows = {l.split("\t")[1]: l.split("\t") for l in rep if l.startswith("R\t")}
check(rows["r.SceneColorFringeQuality"][4] == "reasserted" and g.cvars["r.SceneColorFringeQuality"] == 0, "drifted value is set again")
for _ in range(8):   # the game's menu keeps changing it, with the value holding in between
    g.cvars["r.SceneColorFringeQuality"] = 1; g.loop(); g.loop()
check(g.cvars["r.SceneColorFringeQuality"] == 0, "a value the game changes again and again is still held")
for _ in range(10): g.loop()
locked = [c for c in g.executed.values() if c.startswith("r.Cheat.Locked")]
check(len(locked) <= 5, "gives up re-setting a value after 5 tries (%d)" % len(locked))
print("lua mod: %d failed" % fails)
sys.exit(1 if fails else 0)
