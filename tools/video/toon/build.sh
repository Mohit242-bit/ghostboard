#!/bin/bash
# Build the GhostBoard film: drawn scenes, real QNX sessions, voice, sound.
#
#   tools/video/toon/build.sh            render everything, then mix
#   tools/video/toon/build.sh --mix      only redo the sound and the final file
#
# Before: the narration, with an open voice model (see voice.py):
#   ~/.cache/ghostboard-tts/venv/bin/python tools/video/toon/voice.py af_heart
# and the phone clip's frames (PHONE_CLIP, default ~/qnx-hackathon/phone.mp4).
#
# Output: build/video/ghostboard-film.mp4 (1920x1080, 30 fps, captions drawn in).
# Needs google-chrome, ffmpeg, node 20 or later, and python3 with numpy, scipy, soundfile.
# SPDX-FileCopyrightText: 2026 Mohit Rawat
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
OUT="$ROOT/build/video/toon"
FPS=30
JOBS="${JOBS:-3}"
# Chrome draws on the GPU (Vulkan): the hand-drawn wobble filter is 3-4 times faster there.
export CHROME_FLAGS="${CHROME_FLAGS:---enable-gpu --use-angle=vulkan --enable-features=Vulkan --ignore-gpu-blocklist --enable-gpu-rasterization}"
PY="${PY:-$HOME/.cache/ghostboard-tts/venv/bin/python}"
PHONE_CLIP="${PHONE_CLIP:-$HOME/qnx-hackathon/phone.mp4}"
mkdir -p "$OUT/chunks"
[ -f "$OUT/voice/voice.json" ] || { echo "no narration: run tools/video/toon/voice.py first" >&2; exit 1; }
if [ ! -f "$OUT/phone/0001.jpg" ]; then
    mkdir -p "$OUT/phone"
    ffmpeg -nostdin -hide_banner -loglevel error -y -ss 8.5 -t 14 -i "$PHONE_CLIP" -vf "fps=30,scale=1320:-2:flags=lanczos" -q:v 3 "$OUT/phone/%04d.jpg"
fi

PORT=$((8700 + RANDOM % 200))
python3 -m http.server "$PORT" --bind 127.0.0.1 --directory "$ROOT" >/dev/null 2>&1 &
SERVER=$!
trap 'kill $SERVER 2>/dev/null' EXIT
sleep 1
URL="http://127.0.0.1:$PORT/tools/video/toon/toon.html?render"
render() { node --no-warnings --experimental-websocket "$ROOT/tools/video/render.mjs" "$@"; }

render "$OUT/timeline.json" "$URL" 1
TOTAL=$(python3 -c "import json; print(json.load(open('$OUT/timeline.json'))['total'])")
echo "film: $TOTAL s"

if [ "${1:-}" != "--mix" ]; then
    # Render in JOBS pieces at once, each in its own Chrome, then join them.
    : > "$OUT/chunks/list.txt"
    pids=()
    for i in $(seq 0 $((JOBS - 1))); do
        read -r a len < <(python3 -c "
T=$TOTAL; n=$JOBS; f=$FPS; fr=round(T*f); a=round(fr*$i/n); b=round(fr*($i+1)/n); print(a/f, (b-a)/f)")
        render "$OUT/chunks/$i.mp4" "$URL" "$len" "$a" "$FPS" 1 > "$OUT/chunks/$i.log" 2>&1 &
        pids+=($!)
        echo "file '$OUT/chunks/$i.mp4'" >> "$OUT/chunks/list.txt"
    done
    for p in "${pids[@]}"; do wait "$p"; done
    cat "$OUT"/chunks/*.log
    ffmpeg -nostdin -hide_banner -loglevel error -y -f concat -safe 0 -i "$OUT/chunks/list.txt" -c copy "$OUT/picture.mp4"
fi

# The sound, brought to YouTube's loudness with a fixed gain and a limiter.
"$PY" "$ROOT/tools/video/toon/sound.py" "$OUT/timeline.json" "$OUT/mix.wav"
read -r I TP < <(ffmpeg -nostdin -hide_banner -nostats -i "$OUT/mix.wav" -af ebur128=peak=true -f null - 2>&1 |
    awk '/Summary/ {s = 1} s && / I:/ {i = $2} s && /Peak:/ {p = $2} END {print i, p}')
gain=$(python3 -c "print(round(-14.5 - ($I), 2))")
echo "sound: $I LUFS, peak $TP dBTP; gain $gain dB"
ffmpeg -nostdin -hide_banner -loglevel error -y -i "$OUT/picture.mp4" -i "$OUT/mix.wav" -map 0:v -map 1:a \
    -af "volume=${gain}dB,alimiter=limit=0.84:attack=3:release=60:level=false" -c:v copy -c:a aac -b:a 192k -shortest -movflags +faststart \
    "$ROOT/build/video/ghostboard-film.mp4"
echo "built $ROOT/build/video/ghostboard-film.mp4"
