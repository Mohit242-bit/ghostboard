#!/bin/bash
# Build the demo video from the recorded QNX sessions and the cards.
#
#   tools/video/build.sh              renders every segment, then joins them
#   tools/video/build.sh <name>...    re-renders the named segments, then joins
#   tools/video/build.sh --join       only joins segments already rendered
#
# Every frame comes from a real session recorded on QNX 8.0 (docs/demo/recordings,
# made by tools/record_session.py) or from tools/video/cards.html. Output:
# build/video/ghostboard-demo.mp4 (1920x1080, 30 fps, silent stereo track for the
# voice-over) and build/video/timeline.txt (when each segment starts).
#
# Needs google-chrome, ffmpeg and node 20 or later.
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/build/video"
FPS=30
FADE=0.3
mkdir -p "$OUT/seg"

# kind  name                 from   seconds  page options
# A "clip" is a video file of your own (the phone scene): it is used when the
# file exists (PHONE_CLIP, default ~/qnx-hackathon/phone.mp4) and skipped otherwise.
SEGMENTS="
replay  motor-reverse        0.6    6        -
card    title                0      4.5      -
card    before               0      11       -
replay  qnx-proof            0.3    13.9     term=380
card    how                  0      7        -
card    conformance          0      6.5      -
clip    phone                0      20       -
card    loop                 0      7        -
replay  sht3x-noise          6.0    19.5     term=300
replay  crash                4.5    8.5      term=300
card    unreleased           0      4.5      -
replay  stepper-backwards    0.5    12.5     -
card    proof                0      15       -
card    findings             0      9        -
card    impact               0      11       -
card    end                  0      7        -
"
PHONE_CLIP="${PHONE_CLIP:-$HOME/qnx-hackathon/phone.mp4}"

if [ "${1:-}" != "--join" ]; then
    [ -f "$OUT/proof/prs_c.png" ] || "$ROOT/tools/video/snaps.sh"     # GitHub screenshots for the evidence card
    PORT=$((8700 + RANDOM % 200))
    python3 -m http.server "$PORT" --bind 127.0.0.1 --directory "$ROOT" >/dev/null 2>&1 &
    SERVER=$!
    trap 'kill $SERVER 2>/dev/null' EXIT
    sleep 1
    i=0
    while read -r kind name from secs opts; do
        [ -n "$kind" ] || continue
        i=$((i + 1))
        if [ $# -gt 0 ] && [[ " $* " != *" $name "* ]]; then continue; fi
        [ "$kind" = clip ] && continue            # clips are prepared when joining
        if [ "$kind" = card ]; then url="http://127.0.0.1:$PORT/tools/video/cards.html?card=$name"
        else url="http://127.0.0.1:$PORT/docs/demo/index.html?replay=$name&render"; fi
        [ "$opts" = - ] || url="$url&$opts"
        raw="$OUT/seg/$(printf %02d $i)-$name.raw.mp4"
        node --no-warnings --experimental-websocket "$ROOT/tools/video/render.mjs" "$raw" "$url" "$secs" "$from" "$FPS"
    done <<< "$SEGMENTS"
fi

# Fade each segment in and out of black, then join them.
: > "$OUT/seg/list.txt"
: > "$OUT/timeline.txt"
t=0
i=0
while read -r kind name from secs opts; do
    [ -n "$kind" ] || continue
    i=$((i + 1))
    base="$OUT/seg/$(printf %02d $i)-$name"
    if [ "$kind" = clip ]; then
        [ -f "$PHONE_CLIP" ] || { echo "no $PHONE_CLIP: the $name scene is left out"; continue; }
        # Fit the clip into 1920x1080 (letterboxed if it is not 16:9), 30 fps, no sound.
        ffmpeg -nostdin -hide_banner -loglevel error -y -ss "$from" -t "$secs" -i "$PHONE_CLIP" -an \
            -vf "scale=1920:1080:force_original_aspect_ratio=decrease,pad=1920:1080:(ow-iw)/2:(oh-ih)/2:color=0x0f1115,fps=$FPS,format=yuv420p" \
            -c:v libx264 -preset medium -crf 16 "$base.raw.mp4"
        secs=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$base.raw.mp4" | xargs printf %.2f)
    fi
    out_fade=$(echo "$secs - $FADE" | bc)
    ffmpeg -nostdin -hide_banner -loglevel error -y -i "$base.raw.mp4" \
        -vf "fade=t=in:st=0:d=$FADE,fade=t=out:st=$out_fade:d=$FADE" \
        -c:v libx264 -preset medium -crf 16 -pix_fmt yuv420p -r "$FPS" "$base.mp4"
    echo "file '$base.mp4'" >> "$OUT/seg/list.txt"
    printf "%6.1f  %-6s %s (%ss)\n" "$t" "$kind" "$name" "$secs" >> "$OUT/timeline.txt"
    t=$(echo "$t + $secs" | bc)
done <<< "$SEGMENTS"
ffmpeg -nostdin -hide_banner -loglevel error -y -f concat -safe 0 -i "$OUT/seg/list.txt" -c copy "$OUT/picture.mp4"
ffmpeg -nostdin -hide_banner -loglevel error -y -i "$OUT/picture.mp4" -f lavfi -i anullsrc=r=48000:cl=stereo \
    -map 0:v -map 1:a -c:v copy -c:a aac -b:a 128k -shortest -movflags +faststart "$OUT/ghostboard-demo.mp4"
printf "%6.1f  end\n" "$t" >> "$OUT/timeline.txt"
echo "built $OUT/ghostboard-demo.mp4 ($(printf %.1f "$t") s)"
cat "$OUT/timeline.txt"
