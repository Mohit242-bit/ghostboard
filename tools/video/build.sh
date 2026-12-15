#!/bin/bash
# Build the demo video from the recorded QNX sessions and the cards.
#
#   tools/video/build.sh              renders every segment, then joins them
#   tools/video/build.sh <name>...    re-renders the named segments, then joins
#   tools/video/build.sh --join       only joins segments already rendered
#
# Every frame comes from a real session recorded on QNX 8.0 (docs/demo/recordings,
# made by tools/record_session.py), from tools/video/cards.html, or from your own
# phone clip. Recordings and cards play SPEED times faster than they were
# recorded (default 1.25); the phone clip plays at its real speed. The picture
# is shrunk a little to leave a strip at the bottom for the captions.
#
# Output, in build/video/:
#   ghostboard-demo.mp4               1920x1080, 30 fps, silent stereo track
#   ghostboard-demo-teleprompter.mp4  the same with the voice-over lines, to read from
#   timeline.txt                      when each segment starts
#
# Needs google-chrome, ffmpeg (with libass) and node 20 or later.
# SPDX-FileCopyrightText: 2026 Mohit Rawat
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/build/video"
FPS=30
FADE=0.3
SPEED="${SPEED:-1.25}"
# The picture is scaled to 1776x1000 and centred at the top; the 80 px strip
# below it holds the captions (tools/video/subs.py).
BAND="scale=1776:1000:flags=lanczos,pad=1920:1080:72:0:color=0x0f1115"
mkdir -p "$OUT/seg"

# kind  name                 from   seconds  page options  [hold]
# "from" and "seconds" are in recording time (divided by SPEED in the video).
# "hold" (optional) is AT+SECS: the picture stops at AT seconds into the scene
# (in video time, or "end") for SECS seconds, so that it waits for the voice.
# A "clip" is a video file of your own (the phone scene), at its real speed: it
# is used when the file exists (PHONE_CLIP, default ~/qnx-hackathon/phone.mp4)
# and left out otherwise.
SEGMENTS="
replay  motor-reverse        0.6    4.15     -         end+1.5
card    title                0      8        -
card    before               0      12       -
replay  qnx-proof            0.3    15.5     term=380
card    how                  0      10.5     -
card    conformance          0      7        -
card    realchips            0      6.8      -
clip    phone                5.8    15       -
replay  sht3x-noise          6.0    14       term=300  6.9+5.4
replay  crash                3.5    13       term=300
card    unreleased           0      5        -
replay  stepper-backwards    0.5    15       -
card    proof                0      12       -
card    findings             0      6.5      -
card    pi4                  0      12.5     -
replay  pi4-driver           0.3    22       term=300
card    why                  0      20       -
card    end                  0      9.5      -
"
PHONE_CLIP="${PHONE_CLIP:-$HOME/qnx-hackathon/phone.mp4}"
# Where the phone clip goes inside the "phone" card (its .hole, in 1920x1080).
HOLE_X=146 HOLE_Y=146 HOLE_W=1624 HOLE_H=920

render() {    # render <out.mp4> <url> <seconds in the video> <from>
    node --no-warnings --experimental-websocket "$ROOT/tools/video/render.mjs" "$1" "$2" "$3" "$4" "$FPS" "$SPEED"
}

PORT=$((8700 + RANDOM % 200))
python3 -m http.server "$PORT" --bind 127.0.0.1 --directory "$ROOT" >/dev/null 2>&1 &
SERVER=$!
trap 'kill $SERVER 2>/dev/null' EXIT
sleep 1

if [ "${1:-}" != "--join" ]; then
    [ -f "$OUT/proof/prs_c.png" ] || "$ROOT/tools/video/snaps.sh"     # GitHub screenshots for the evidence card
    i=0
    while read -r kind name from secs opts hold; do
        [ -n "$kind" ] || continue
        i=$((i + 1))
        if [ $# -gt 0 ] && [[ " $* " != *" $name "* ]]; then continue; fi
        [ "$kind" = clip ] && { rm -f "$OUT/seg/frame-$name.png"; continue; }   # clips are prepared when joining
        if [ "$kind" = card ]; then url="http://127.0.0.1:$PORT/tools/video/cards.html?card=$name"
        else url="http://127.0.0.1:$PORT/docs/demo/index.html?replay=$name&render"; fi
        [ "$opts" = - ] || url="$url&$opts"
        render "$OUT/seg/$(printf %02d $i)-$name.raw.mp4" "$url" "$(echo "scale=3; $secs / $SPEED" | bc)" "$from"
    done <<< "$SEGMENTS"
fi

# Fade each segment in and out of black, shrink it above the caption strip, join.
: > "$OUT/seg/list.txt"
: > "$OUT/timeline.txt"
t=0
i=0
while read -r kind name from secs opts hold; do
    [ -n "$kind" ] || continue
    i=$((i + 1))
    base="$OUT/seg/$(printf %02d $i)-$name"
    if [ "$kind" = clip ]; then
        [ -f "$PHONE_CLIP" ] || { echo "no $PHONE_CLIP: the $name scene is left out"; continue; }
        # The clip, at its real speed, inside the card that labels it.
        [ -f "$OUT/seg/frame-$name.png" ] || {
            render "$OUT/seg/frame-$name.mp4" "http://127.0.0.1:$PORT/tools/video/cards.html?card=$name" 0.1 0
            ffmpeg -nostdin -hide_banner -loglevel error -y -i "$OUT/seg/frame-$name.mp4" -frames:v 1 "$OUT/seg/frame-$name.png"
        }
        ffmpeg -nostdin -hide_banner -loglevel error -y -loop 1 -framerate "$FPS" -i "$OUT/seg/frame-$name.png" \
            -ss "$from" -t "$secs" -i "$PHONE_CLIP" -an -filter_complex \
            "[1:v]scale=$HOLE_W:$HOLE_H:force_original_aspect_ratio=decrease:flags=lanczos,setsar=1[c];[0:v][c]overlay=x=$HOLE_X+($HOLE_W-overlay_w)/2:y=$HOLE_Y+($HOLE_H-overlay_h)/2:shortest=1,fps=$FPS,format=yuv420p" \
            -c:v libx264 -preset medium -crf 16 "$base.raw.mp4"
    fi
    src="$base.raw.mp4"
    if [ -n "${hold:-}" ]; then
        # Stop the picture at AT for SECS seconds (AT "end": after the last frame).
        at=${hold%+*} hsecs=${hold#*+}
        len=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$src")
        if [ "$at" = end ] || [ "$(echo "$at >= $len - 0.05" | bc)" = 1 ]; then
            ffmpeg -nostdin -hide_banner -loglevel error -y -i "$src" -vf "tpad=stop_mode=clone:stop_duration=$hsecs" \
                -c:v libx264 -preset medium -crf 16 -pix_fmt yuv420p "$base.held.mp4"
        else
            ffmpeg -nostdin -hide_banner -loglevel error -y -i "$src" -filter_complex \
                "[0:v]split[x][y];[x]trim=end=$at,setpts=PTS-STARTPTS,tpad=stop_mode=clone:stop_duration=$hsecs[a];[y]trim=start=$at,setpts=PTS-STARTPTS[b];[a][b]concat=n=2:v=1:a=0[v]" \
                -map "[v]" -c:v libx264 -preset medium -crf 16 -pix_fmt yuv420p "$base.held.mp4"
        fi
        src="$base.held.mp4"
    fi
    secs=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$src" | xargs printf %.2f)
    out_fade=$(echo "$secs - $FADE" | bc)
    ffmpeg -nostdin -hide_banner -loglevel error -y -i "$src" \
        -vf "$BAND,fade=t=in:st=0:d=$FADE,fade=t=out:st=$out_fade:d=$FADE" \
        -c:v libx264 -preset medium -crf 16 -pix_fmt yuv420p -r "$FPS" "$base.mp4"
    echo "file '$base.mp4'" >> "$OUT/seg/list.txt"
    printf "%6.2f  %-6s %s (%ss)\n" "$t" "$kind" "$name" "$secs" >> "$OUT/timeline.txt"
    t=$(echo "$t + $secs" | bc)
done <<< "$SEGMENTS"
ffmpeg -nostdin -hide_banner -loglevel error -y -f concat -safe 0 -i "$OUT/seg/list.txt" -c copy "$OUT/picture.mp4"
ffmpeg -nostdin -hide_banner -loglevel error -y -i "$OUT/picture.mp4" -f lavfi -i anullsrc=r=48000:cl=stereo \
    -map 0:v -map 1:a -c:v copy -c:a aac -b:a 128k -shortest -movflags +faststart "$OUT/ghostboard-demo.mp4"
printf "%6.2f  end\n" "$t" >> "$OUT/timeline.txt"
echo "built $OUT/ghostboard-demo.mp4 ($(printf %.1f "$t") s)"
cat "$OUT/timeline.txt"

# The teleprompter copy: the lines to say, in the caption strip.
python3 "$ROOT/tools/video/subs.py"
ffmpeg -nostdin -hide_banner -loglevel error -y -i "$OUT/ghostboard-demo.mp4" -vf "subtitles=$OUT/teleprompter.ass" \
    -c:v libx264 -preset medium -crf 18 -c:a copy -movflags +faststart "$OUT/ghostboard-demo-teleprompter.mp4"
echo "built $OUT/ghostboard-demo-teleprompter.mp4"
