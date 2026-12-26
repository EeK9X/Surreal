# Finding games, under Wine: what the stores' own files say, however odd, never makes Surreal pick the wrong folder, name or version.
# Usage: python3 tests/test_games.py <wine runner script> <WINEPREFIX> <path to Surreal.exe>
import os, shutil, subprocess
from harness import *

G, ST = os.path.join(C, "Games"), os.path.join(C, "SteamTest")
def listed(): return {l.split("|")[0]: l.split("|") for l in run("--list").splitlines()}
def unreal(root, build="++UE5+Release-5.3"):
    put(os.path.join(root, "Proj", "Binaries", "Win64", "Proj-Win64-Shipping.exe"), b"MZ" + b"\0" * 4000 + build.encode("utf-16-le") + b"\0" * 2000)
    os.makedirs(os.path.join(root, "Proj", "Content", "Paks"), exist_ok=True)

# ---- Steam
fresh(); shutil.rmtree(ST, ignore_errors=True)
subprocess.run([W, "reg", "add", r"HKCU\Software\Valve\Steam", "/v", "SteamPath", "/d", "c:/SteamTest", "/f"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
def manifest(n, text): put(os.path.join(ST, "steamapps", "appmanifest_%s.acf" % n), ('"AppState"\n{\n' + text + '}\n').encode())
unreal(os.path.join(ST, "steamapps", "common", "Best"))
manifest("111", '\t"appid"\t\t"111"\n\t"name"\t\t"No folder"\n')
manifest("222", '\t"appid"\t\t"222"\n\t"name"\t\t"The \\"Best\\" Game"\n\t"installdir"\t\t"Best"\n')
manifest("333", '\t"appid"\t\t"333 & calc"\n\t"name"\t\t"Odd id"\n\t"installdir"\t\t"Best"\n')
manifest("444", '\t"appid"\t\t"444"\n\t"name"\t\t"Up"\n\t"installdir"\t\t"..\\\\common"\n')
unreal(os.path.join(ST, "steamapps", "common", "Wait... What")); manifest("555", '\t"appid"\t\t"555"\n\t"name"\t\t"Dots"\n\t"installdir"\t\t"Wait... What"\n')
l = listed()
check("steam:222" in l and l["steam:222"][1] == 'The "Best" Game', "a Steam game's name keeps its quotes")
check("steam:111" not in l and "steam:444" not in l, "a Steam manifest without its own folder isn't a game")
check("steam:555" in l, "a folder name with dots in it is fine")
check(not any("calc" in k for k in l) and run("--scs-command", "steam:333 & calc").startswith("error"), "a Steam id is digits only, so nothing else gets into a command line")
put(os.path.join(DATA, "Games", "steam_222.ini"), "\ufeff[Selection]\r\nProfile=0\r\nLaunchArgs=-name \u00e9\u65e5\r\n".encode("utf-16-le"))
check("uri steam://run/222//-name%20%C3%A9%E6%97%A5/" in run("--engine", "steam:222"), "start-up options with other letters reach Steam as typed")
subprocess.run([W, "reg", "delete", r"HKCU\Software\Valve\Steam", "/f"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); shutil.rmtree(ST)

# ---- Xbox app
XB, PK = os.path.join(C, "XboxGames", "Reach"), os.path.join(LOCAL, "Packages", "Pub.Reach_abc")
unreal(os.path.join(XB, "Content")); os.makedirs(PK, exist_ok=True)
put(os.path.join(XB, "Content", "MicrosoftGame.config"), b'<Game><Identity Name="Pub.Reach"/><ExecutableList><Executable Name="a.exe" Id="ReachApp"/></ExecutableList><ShellVisuals DefaultDisplayName="Reach"/></Game>')
check("uri shell:AppsFolder\\Pub.Reach_abc!ReachApp" in run("--engine", "xbox:Reach"), "an Xbox game is started by its own program id")
shutil.rmtree(os.path.dirname(XB)); shutil.rmtree(PK)

# ---- versions and files
part = 4 << 20   # Surreal reads the program in parts of this size
put(os.path.join(G, "Split", "Proj", "Binaries", "Win64", "Proj-Win64-Shipping.exe"), b"MZ" + b"\0" * (part - 2 - 34) + "++UE4+Release-4.27".encode("utf-16-le") + b"\0" * 2000)
os.makedirs(os.path.join(G, "Split", "Proj", "Content", "Paks"))
check(" 4.27 build string" in run("--add", r"C:\Games\Split"), "an engine version that sits across two reads is read whole")
put(os.path.join(BIN, "notes.txt"))
o = run("--add", r"C:\Games\High On Life\Oregon\Binaries\Win64\notes.txt")
check(not o.startswith("added") or HOL in o, "a text file picked in the program's folder isn't taken for the program")
sub = os.path.join(G, "SubUnity", "bin"); put(os.path.join(sub, "Sub.exe"), b"MZ" + b"\0" * 3000); os.makedirs(os.path.join(sub, "Sub_Data", "Managed")); shutil.copy(EXE, os.path.join(sub, "UnityPlayer.dll"))
u = add(r"C:\Games\SubUnity")
check(listed()[u][10].count(".") == 2, "Unity's version is read from the folder the program is in")
shutil.rmtree(APP)
done()
