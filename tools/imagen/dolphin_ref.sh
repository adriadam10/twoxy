#!/usr/bin/env bash
# A reference capture of the game in Dolphin, a tool outside the runtime: 1x internal resolution, a lossless RGB
# frame dump (FFV1, the game's raw 640x456 XFB) and the audio, with Wii Remote 1 (and its Nunchuk) driven through a
# named pipe. It runs inside a virtual KWin, so nothing shows on the desktop.
#
# Why: a video from the internet only tells what is on screen (its capture and compression change levels, gamma and
# sharpness); vsref.py against this dump also judges colour (the title: mean error 0.017).
#
# Usage: tools/imagen/dolphin_ref.sh NAME SECONDS [T:CMD]...
#   T: seconds after the start; CMD: Dolphin's pipe input, "PRESS A", "RELEASE A", "PRESS B"..., and "SET MAIN X Y"
#   (0..1, 0.5 the centre) to aim the pointer (the file select screen needs it); measured on the file select screen,
#   the pointer lands at about x = 1.31*X - 0.15, y = 1.2*Y - 0.17 of the picture (Mario's icon 0.28 0.39, its OK
#   0.60 0.81, Start 0.69 0.88)
#   e.g. NAME=title 45 "12:PRESS A" "13:RELEASE A" (A on the strap screen: the title by ~15 s)
#   Writes build/ref/NAME.avi and build/ref/NAME_dsp.wav (the DSP's mix); compare with
#   uv run tools/imagen/vsref.py SHOT.png build/ref/NAME.avi
# DOLPHIN_STAGE=Galaxy:N: a new file enters that stage instead of the prologue (dolphin_stage.py, Dolphin's
# TWOXY_STAGE); the game's save in Dolphin's NAND is moved to data.prev so file 1 is new (the prologue's route).
# DOLPHIN: the dolphin-emu binary (default: the one in PATH). Without root it runs from the distribution's package
# unpacked anywhere (its missing libraries alongside), with DOLPHIN_LIBS pointing at their folder.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
name=$1; secs=$2; shift 2
dolphin=${DOLPHIN:-$(command -v dolphin-emu)}
game=$root/game/sys/main.dol
[ -f "$game" ] || { echo "no game at $game: link the extracted disc as game/" >&2; exit 1; }
work=$root/build/dolphin
user=$work/user
out=$root/build/ref
rm -rf "$user/Dump"
mkdir -p "$user/Config" "$user/Pipes" "$user/GameSettings" "$out"
rm -f "$user/GameSettings/SB4E01.ini"
if [ -n "${DOLPHIN_STAGE:-}" ]; then
  python3 "$root/tools/imagen/dolphin_stage.py" "$DOLPHIN_STAGE" > "$user/GameSettings/SB4E01.ini"
  data=$user/Wii/title/00010000/53423445/data
  if [ -d "$data" ]; then rm -rf "$data.prev"; mv "$data" "$data.prev"; fi
fi
[ -p "$user/Pipes/pipe1" ] || mkfifo "$user/Pipes/pipe1"
cat > "$user/Config/Dolphin.ini" <<'EOF'
[Core]
GFXBackend = Vulkan
SIDevice0 = 0
WiimoteContinuousScanning = False
[Interface]
ConfirmStop = False
[Analytics]
PermissionAsked = True
Enabled = False
[AutoUpdate]
UpdateTrack =
[DSP]
Backend = No Audio Output
DumpAudio = True
DumpAudioSilent = True
[Movie]
DumpFrames = True
DumpFramesSilent = True
EOF
cat > "$user/Config/GFX.ini" <<'EOF'
[Settings]
InternalResolution = 1
DumpFormat = avi
DumpCodec = ffv1
FrameDumpsResolutionType = 2
EOF
cat > "$user/Config/WiimoteNew.ini" <<'EOF'
[Wiimote1]
Source = 1
Device = Pipe/0/pipe1
Buttons/A = `Button A`
Buttons/B = `Button B`
Buttons/+ = `Button START`
Extension = Nunchuk
IR/Up = `Axis MAIN Y -`
IR/Down = `Axis MAIN Y +`
IR/Left = `Axis MAIN X -`
IR/Right = `Axis MAIN X +`
EOF
inner=$work/inner.sh
{
  echo '#!/usr/bin/env bash'
  [ -n "${DOLPHIN_LIBS:-}" ] && echo "export LD_LIBRARY_PATH=$DOLPHIN_LIBS"
  echo "export QT_QPA_PLATFORM=wayland"
  echo "$dolphin -b -u $user -e $game > $work/dolphin.log 2>&1 &"
  echo 'pid=$!'
  echo "exec 3> $user/Pipes/pipe1"
  echo 'start=$(date +%s)'
  for step in "$@"; do
    echo "until (( \$(date +%s) >= start + ${step%%:*} )); do sleep 0.2; done; echo '${step#*:}' >&3"
  done
  echo "until (( \$(date +%s) >= start + $secs )); do sleep 0.5; done"
  echo 'kill $pid; wait $pid || true'
} > "$inner"
chmod +x "$inner"
timeout $((secs + 60)) kwin_wayland --virtual --xwayland --width 854 --height 480 --socket "twoxy-dolphin-$$" \
  --exit-with-session="$inner" > "$work/kwin.log" 2>&1 || true
frames=$(ls "$user"/Dump/Frames/*.avi 2>/dev/null | head -1)
[ -n "$frames" ] || { tail -20 "$work/dolphin.log" >&2; exit 1; }
mv "$frames" "$out/$name.avi"
mv "$(ls "$user"/Dump/Audio/*_dspdump.wav | head -1)" "$out/${name}_dsp.wav"
ls -la "$out/$name.avi" "$out/${name}_dsp.wav"
