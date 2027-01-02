#!/bin/sh
# Renders every screen to PNG through Surreal's --shot mode, from a fresh fixture state.
# Usage: tests/screenshots.sh <wine runner> <WINEPREFIX> <Surreal.exe> <output folder> [readme]
#   PART=0 PARTS=4 in the environment: every fourth picture only, to run parts at the same time, each with a prefix of its own.
#   readme: only the README gallery (docs/screenshots), rendered at 500% and downscaled once to 2400 px wide.
#   Needs Microsoft's Segoe UI Variable (Text, Display, Small; every weight under one family name) in the
#   prefix's Fonts folder and listed under HKLM\Software\Microsoft\Windows NT\CurrentVersion\Fonts, or
#   DirectWrite falls back to another font: check the pictures. Never commit the font files. Made-up games only.
mkdir -p "$4"
W=$(realpath "$1"); P=$(realpath "$2"); EXE=$(realpath "$3"); O=$(realpath "$4"); R="$5"
D="$P/drive_c/surreal"
HERE=$(cd "$(dirname "$0")" && pwd)
rm -rf "$D"; mkdir -p "$D/shots" "$O"
cp "$EXE" "$D/"
x86_64-w64-mingw32-windres "$HERE/fake_dlssx.rc" -O coff -o "$D/dlssx.o" && x86_64-w64-mingw32-gcc -O2 -s -municode -o "$D/DLSSX.exe" "$HERE/fake_dlssx.c" "$D/dlssx.o"
rm -rf "$P/drive_c/users/$(id -un)/AppData/LocalLow/Pine Studio" "$P/drive_c/users/$(id -un)/AppData/Local/Hellblade2" "$P/drive_c/users/$(id -un)/AppData/Local/Oregon" "$P/drive_c/users/$(id -un)/AppData/Local/Arena" "$P/drive_c/users/$(id -un)/AppData/Local/End" "$P/drive_c/users/$(id -un)/AppData/Local/SwGame" "$P/drive_c/users/$(id -un)/AppData/Local/DeadIsland"
export SURREAL_TEST_GPU="24564|NVIDIA GeForce RTX 4090" SURREAL_TEST_PC="32768|8" SURREAL_TEST_HZ=144 SURREAL_TEST_HDR='C:\surreal\screen.txt'
printf 1 > "$D/screen.txt"
python3 "$HERE/make_fixtures.py" "$P" "$D/Data" >/dev/null
cd "$D" || exit 1
HB=manual:c383ce3ae00f; HOL=manual:8def512991de; FF=manual:36904a21f95f; AC=manual:d1b136c8dd1d
N=0; mine() { N=$((N + 1)); [ $((N % ${PARTS:-1})) = "${PART:-0}" ]; }
rshot() { [ -n "$R" ] && mine || return 0; name=$1; shift; timeout 180 "$W" Surreal.exe --shot "C:\\surreal\\shots\\$name.png" --scale 5 "$@" --out 'C:\surreal\o.txt' >/dev/null 2>&1; cat o.txt; }
run() { timeout 90 "$W" Surreal.exe "$@" --out 'C:\surreal\o.txt' >/dev/null 2>&1; }
shot() { [ -z "$R" ] && mine || return 0; name=$1; shift; timeout 90 "$W" Surreal.exe --shot "C:\\surreal\\shots\\$name.png" "$@" --out 'C:\surreal\o.txt' >/dev/null 2>&1; cat o.txt; }
printf '[App]\r\nFirstRunDone=1\r\n[Tools]\r\nDLSSX=C:\\surreal\\DLSSX.exe\r\n' > Data/Surreal.ini
run --add 'C:\Games\Hellblade2\Hellblade2\Binaries\Win64\Hellblade2-Win64-Shipping.exe' --name "Senua's Saga: Hellblade II"
run --add 'C:\Games\High On Life' --name 'High On Life'
run --add 'C:\Games\FF7R' --name 'Final Fantasy VII Remake Intergrade'
run --add 'C:\Games\Arena' --name 'Arena Shooter'
run --add 'C:\Games\Jedi' --name 'Star Wars Jedi: Survivor'
JD=$(sed -n 's/^added \([^ ]*\).*/\1/p' o.txt | tr -d '\r')
python3 - "$D" <<'PY'
import sys, os
def pm(path, spikes):
    rows = ["Application,ProcessID,SwapChainAddress,MsBetweenPresents"]; t = 0.0; n = 0
    while t < 70.0:
        ft = 9.0 + (n % 7) * 0.3
        if t > 12 and n % 450 == 0 and spikes: ft = 48.0 + spikes; spikes -= 1
        rows.append("JediSurvivor.exe,1,0x1,%.3f" % ft); t += ft / 1000; n += 1
    open(path, "w").write("\n".join(rows) + "\n")
pm(os.path.join(sys.argv[1], "a.csv"), 12); pm(os.path.join(sys.argv[1], "b.csv"), 3)
PY
run --analyze 'C:\surreal\a.csv' --exe JediSurvivor.exe --skip 10 --game $JD --label "Surreal off"
run --analyze 'C:\surreal\b.csv' --exe JediSurvivor.exe --skip 10 --game $JD --label "Recommended"
run --game $HB --caps rt=1,lumen=1,nanite=1,vsm=1,hwlumen=0
run --apply $HB --profile 2 --live 1
sleep 1
M="$P/drive_c/Games/Hellblade2/Hellblade2/Binaries/Win64/ue4ss/Mods/SurrealLive"
python3 - "$M" <<'PY'
import sys, os
m = sys.argv[1]
rows = [l.split("\t") for l in open(os.path.join(m, "list.txt")) if l[:2] in ("S\t", "V\t")]
out = ["T\t1", "E\t5.3.2", "B\t1", "C\tr.RayTracing\t1\t", "C\tr.DynamicGlobalIlluminationMethod\t1\t", "C\tr.Nanite\t1\t"]
for i, r in enumerate(rows):
    k, v = r[1], r[2].strip()
    st = "diff" if k == "r.Streaming.PoolSize" else "absent" if k.startswith("r.TSR") else "ok"
    out.append("\t".join(["R", k, v, "3000" if st == "diff" else ("" if st == "absent" else v), st]))
open(os.path.join(m, "report.txt"), "w").write("\n".join(out) + "\n")
PY
run --report $HB
run --apply $HOL --profile 2
run --apply $AC --profile 2
shot 01-overview --game $HB --tab 0
shot 02-stutter --game $HB --tab 1
shot 03-clarity --game $HB --tab 2
shot 04-quality --game $HB --tab 3
shot 05-lighting-ue5 --game $HB --tab 4
shot 06-input --game $HB --tab 5
shot 07-verify --game $HB --tab 6
shot 08-verify-report --game $HB --tab 6 --scroll 640
shot 09-tools --game $HB --tab 7
shot 10-advanced --game $HB --tab 8
shot 11-settings --game $HB --settings
shot 12-lighting-ue4 --game $HOL --tab 4
shot 13-anticheat --game $AC --tab 0
shot 14-config-unknown --game $FF --tab 0
shot 15-pick-a-game
shot 16-first-run --dialog firstrun
shot 17-confirm --game $HB --tab 7 --dialog confirm
shot 18-progress --game $HB --tab 6 --dialog progress
shot 19-light --game $HB --tab 0 --theme light
shot 20-light-lighting --game $HB --tab 4 --theme light
shot 21-min-size --game $HB --tab 1 --size 1100x720
shot 22-scale-300 --game $HB --tab 0 --size 1280x800 --scale 3
shot 23-tech-names --game $HB --tab 6 --scroll 640 --tech
shot 24-pending --game $HB --tab 3 --profile 3
shot 25-toast --game $HB --tab 0 --profile 2 --dialog toast
shot 26-sticky-tabs --game $HB --tab 1 --scroll 520 --size 1100x720
shot 27-jedi-stutter --game $JD --tab 1
shot 28-verify-stutter-check --game $JD --tab 6 --scroll 420
shot 29-tools-upscalers --game $JD --tab 7 --scroll 300
shot 30-jedi-lighting --game $JD --tab 4
shot 31-verify-stutter-light --game $JD --tab 6 --scroll 420 --theme light
shot 32-verify-stutter-300 --game $JD --tab 6 --scroll 420 --size 1280x800 --scale 3
shot 33-verify-stutter-tech --game $JD --tab 6 --scroll 420 --tech
shot 52-upscaler --game $JD --profile 2 --pick upscaler=2,upscalemode=2 --tab 10
shot 53-upscaler-light --game $JD --profile 2 --pick upscaler=2,upscalemode=2 --tab 10 --theme light
shot 54-upscaler-narrow --game $JD --profile 2 --pick upscaler=2,upscalemode=2 --tab 10 --size 1100x720
shot 58-presets --game $HB --tab 1 --dialog presets
shot 59-presets-light-narrow --game $HB --tab 6 --dialog presets --size 1100x720 --theme light
shot 60-presets-300 --game $HB --tab 1 --dialog presets --size 1280x800 --scale 3
shot 61-tab-menu --game $HB --tab 6 --dialog tabmenu
shot 62-preset-custom --game $JD --profile 2 --pick upscaler=2,taa=2,sharpen=2,pso_shared=0 --tab 0
shot 55-hdr --game $HB --tab 11
shot 56-hdr-300 --game $HB --tab 11 --size 1280x800 --scale 3
rshot upscaler --game $JD --profile 2 --pick upscaler=2,upscalemode=2 --tab 10
rshot hdr --game $HB --tab 11
rshot improvements --game $HB --tab 12
rshot overview --game $HB --tab 0
rshot presets --game $HB --tab 1 --dialog presets
rshot stutter --game $HB --tab 1
rshot clarity --game $HB --tab 2
rshot quality --game $HB --tab 3
rshot lighting --game $HB --tab 4
rshot input-lag --game $HB --tab 5
rshot verify --game $HB --tab 6 --scroll 640
rshot tools --game $HB --tab 7
rshot settings --game $HB --settings
# 1.2: other engines
add_id() { run --add "$1" --name "$2"; sed -n 's/^added \([^ ]*\).*/\1/p' o.txt | tr -d '\r'; }
UN=$(add_id 'C:\Games\Valley' 'Valley Days')
DS=$(add_id 'C:\Games\Dead Space' 'Dead Space')
RE=$(add_id 'C:\Games\RE4' 'Resident Evil 4')
OT=$(add_id 'C:\Games\Indie\indie.exe' 'Indie Game')
printf '[HITCH] 34 ms\n[HITCH] 25 ms\n' > "$P/drive_c/Games/Dead Space/ishimurapatch.log"
run --apply $UN --profile 2 --pick u_gfxjobs=1,u_api=2
shot 34-unity-overview --game $UN --tab 0
shot 35-unity-stutter --game $UN --tab 1
shot 36-unity-advanced --game $UN --tab 8
shot 37-deadspace-stutter --game $DS --tab 1
shot 38-deadspace-tools --game $DS --tab 7
shot 39-deadspace-verify --game $DS --tab 6
shot 40-re-tools --game $RE --tab 7
shot 41-other-overview --game $OT --tab 0
shot 57-other-upscaler --game $OT --tab 10
shot 42-deadspace-light --game $DS --tab 1 --theme light
shot 43-unity-300 --game $UN --tab 0 --size 1280x800 --scale 3
shot 44-cfg-dialog --game $DS --tab 7 --dialog cfg
# My setup: a hand-tuned High On Life, saved, with Recommended on top; Hellblade II not saved yet
HC="$P/drive_c/users/$(id -un)/AppData/Local/Oregon/Saved/Config/WindowsNoEditor"
printf '[SystemSettings]\r\nr.FilmGrain=1\r\nr.Foliage.LODDistanceScale=3\r\ngrass.CullDistanceScale=2\r\nr.ViewDistanceScale=1.5\r\n' > "$HC/Engine.ini"
printf '[FoliageQuality@3]\r\nfoliage.DensityScale=1.5\r\n' > "$HC/Scalability.ini"
printf 'MZ' > "$P/drive_c/Games/High On Life/Oregon/Binaries/Win64/nvngx_dlss.dll"
run --restore $HOL
run --my-save $HOL
shot 45-mysetup --game $HOL --tab 9
shot 46-mysetup-light --game $HOL --tab 9 --theme light
run --my-use $HOL --to 2
shot 47-mysetup-surreal --game $HOL --tab 9 --scroll 300
shot 48-mysetup-300 --game $HOL --tab 9 --size 1280x800 --scale 3 --scroll 300
run --my-use $HOL --to 1
run --my-add $HOL --key r.Foliage.LODDistanceScale
shot 49-mysetup-added --game $HOL --tab 9 --scroll 300
shot 50-mysetup-empty --game $HB --tab 9
shot 51-mysetup-narrow --game $HOL --tab 9 --size 1100x720 --scroll 300
rshot my-setup --game $HOL --tab 9
if [ -n "$R" ]; then
  for f in shots/*.png; do convert "$f" -filter Lanczos -resize 2400x -strip "$O/$(basename "$f")"; done
else
  cp shots/*.png "$O"/
fi
