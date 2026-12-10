#!/bin/bash
# Put recorded voice-over lines on the demo video.
#
#   tools/video/mix.sh <folder>
#
# The folder holds one recording per block of tools/video/voiceover.txt, named
# after its segment: title.m4a, how.m4a, button.m4a and so on (any format
# ffmpeg reads: m4a, mp3, wav, ogg, opus, aac). Missing blocks stay silent.
# Each recording is trimmed of leading silence, cleaned (low cut, light noise
# reduction), brought to YouTube loudness, and placed 0.4 s into its segment.
#
# Output: build/video/ghostboard-demo-voice.mp4. Needs build/video/ghostboard-demo.mp4
# and build/video/timeline.txt from tools/video/build.sh.
#
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/build/video"
DIR="${1:?usage: mix.sh <folder with title.m4a, how.m4a, ...>}"
LEAD=0.4

inputs=(-i "$OUT/ghostboard-demo.mp4")
filters=""
labels=""
n=0
while read -r t kind name rest; do
    [ "$kind" = card ] || [ "$kind" = replay ] || continue
    clip=$(ls "$DIR/$name".* 2>/dev/null | head -1 || true)
    [ -n "$clip" ] || continue
    n=$((n + 1))
    inputs+=(-i "$clip")
    ms=$(echo "($t + $LEAD) * 1000 / 1" | bc)
    filters+="[$n:a]silenceremove=start_periods=1:start_threshold=-45dB,highpass=f=80,afftdn=nf=-30,"
    filters+="loudnorm=I=-16:TP=-1.5:LRA=11,aresample=48000,aformat=channel_layouts=stereo,adelay=${ms}|${ms}[v$n];"
    labels+="[v$n]"
    echo "  $name: $(basename "$clip") at $(echo "$t + $LEAD" | bc) s"
done < "$OUT/timeline.txt"
[ $n -gt 0 ] || { echo "mix.sh: no recordings named after a segment in $DIR" >&2; exit 1; }
# Pad (or cut) the voice track to exactly the length of the picture.
dur=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$OUT/ghostboard-demo.mp4")
filters+="${labels}amix=inputs=$n:normalize=0:duration=longest,apad=whole_dur=$dur,atrim=0:$dur[a]"
ffmpeg -nostdin -hide_banner -loglevel error -y "${inputs[@]}" -filter_complex "$filters" \
    -map 0:v -map "[a]" -c:v copy -c:a aac -b:a 192k -movflags +faststart "$OUT/ghostboard-demo-voice.mp4"
echo "built $OUT/ghostboard-demo-voice.mp4 with $n recorded lines"
