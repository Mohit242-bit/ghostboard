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
SEGMENTS="
card    title                0      5.5      -
card    problem              0      6        -
card    how                  0      9        -
replay  button               0.3    8.4      term=120
card    conformance          0      7.5      -
card    faults               0      4.5      -
replay  sht3x-noise          2.0    23.8     term=300
card    unreleased           0      5.5      -
replay  motor-reverse        0.5    14       -
replay  stepper-backwards    0.5    14.5     -
card    findings             0      10       -
replay  crash                0.3    12.7     term=300
replay  rover                8.5    14.8     term=110
card    end                  0      7        -
"

if [ "${1:-}" != "--join" ]; then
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
