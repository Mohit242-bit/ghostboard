#!/bin/bash
# Put the recorded voice-over lines and their captions on the demo video.
#
#   tools/video/mix.sh <folder>
#
# The folder holds one recording per block of tools/video/voiceover.txt, named
# after its segment: motor-reverse.m4a, before.m4a, phone.m4a and so on (any
# format ffmpeg reads: m4a, mp3, wav, ogg, opus, aac). Missing blocks stay silent.
# Each recording is trimmed of silence at both ends, cleaned (low cut, light
# noise reduction), brought to YouTube loudness, and placed 0.4 s into its
# segment. The captions are then timed from the cleaned recordings (each one
# changes at a pause in the voice) and burned into the strip below the picture.
#
# Output, in build/video/:
#   ghostboard-demo-voice.mp4         voice and captions: the one to upload
#   ghostboard-demo-voice-nocaps.mp4  voice only (upload captions.srt with it)
# Needs ghostboard-demo.mp4 and timeline.txt from tools/video/build.sh.
#
# SPDX-FileCopyrightText: 2026 Mohit Rawat
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/build/video"
DIR="${1:?usage: mix.sh <folder with motor-reverse.m4a, before.m4a, ...>}"
LEAD=0.4
mkdir -p "$OUT/voice"
: > "$OUT/voice/durations.txt"
: > "$OUT/voice/pauses.txt"

inputs=(-i "$OUT/ghostboard-demo.mp4")
filters=""
labels=""
n=0
while read -r t kind name rest; do
    [ "$kind" = card ] || [ "$kind" = replay ] || [ "$kind" = clip ] || continue
    clip=$(ls "$DIR/$name".* 2>/dev/null | head -1 || true)
    [ -n "$clip" ] || continue
    # Clean one line: silence off both ends, low cut, light denoise, -16 LUFS.
    wav="$OUT/voice/$name.wav"
    ffmpeg -nostdin -hide_banner -loglevel error -y -i "$clip" -af \
        "silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.05,areverse,silenceremove=start_periods=1:start_threshold=-45dB:start_silence=0.15,areverse,highpass=f=80,afftdn=nf=-50,loudnorm=I=-16:TP=-1.5:LRA=11,aresample=48000,aformat=channel_layouts=stereo" \
        "$wav"
    d=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$wav")
    echo "$name $d" >> "$OUT/voice/durations.txt"
    # The pauses inside the line, where the captions may change.
    ffmpeg -nostdin -hide_banner -nostats -i "$wav" -af silencedetect=noise=-40dB:d=0.12 -f null - 2>&1 |
        grep -oE 'silence_(start|end): [0-9.]+' | awk '{print $2}' | paste - - |
        awk -v n="$name" 'NF == 2 {print n, $1, $2}' >> "$OUT/voice/pauses.txt" || true   # a line may have none
    n=$((n + 1))
    inputs+=(-i "$wav")
    ms=$(echo "($t + $LEAD) * 1000 / 1" | bc)
    filters+="[$n:a]adelay=${ms}|${ms}[v$n];"
    labels+="[v$n]"
done < "$OUT/timeline.txt"
[ $n -gt 0 ] || { echo "mix.sh: no recordings named after a segment in $DIR" >&2; exit 1; }

# Captions timed from the recordings; this also reports any line too long for its slot.
python3 "$ROOT/tools/video/subs.py" "$OUT/voice/durations.txt"

# One voice track, padded (or cut) to exactly the length of the picture.
dur=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$OUT/ghostboard-demo.mp4")
filters+="${labels}amix=inputs=$n:normalize=0:duration=longest,apad=whole_dur=$dur,atrim=0:$dur[a]"
ffmpeg -nostdin -hide_banner -loglevel error -y "${inputs[@]}" -filter_complex "$filters" \
    -map "[a]" -c:a pcm_s24le "$OUT/voice/voice.wav"
# One fixed gain for the whole track: -15 LUFS, near YouTube's -14, with the
# true peak kept under -1.5 dBTP. A fixed gain keeps the lines' relative levels.
read -r I TP < <(ffmpeg -nostdin -hide_banner -nostats -i "$OUT/voice/voice.wav" -af ebur128=peak=true -f null - 2>&1 |
    awk '/Summary/ {s = 1} s && / I:/ {i = $2} s && /Peak:/ {p = $2} END {print i, p}')
gain=$(python3 -c "print(round(min(-15 - ($I), -1.5 - ($TP)), 2))")
echo "voice track: $I LUFS, true peak $TP dBTP; gain ${gain} dB"
ffmpeg -nostdin -hide_banner -loglevel error -y -i "$OUT/ghostboard-demo.mp4" -i "$OUT/voice/voice.wav" \
    -map 0:v -map 1:a -af "volume=${gain}dB" -c:v copy -c:a aac -b:a 192k -movflags +faststart \
    "$OUT/ghostboard-demo-voice-nocaps.mp4"
ffmpeg -nostdin -hide_banner -loglevel error -y -i "$OUT/ghostboard-demo-voice-nocaps.mp4" \
    -vf "subtitles=$OUT/captions.ass" -c:v libx264 -preset medium -crf 16 -c:a copy -movflags +faststart \
    "$OUT/ghostboard-demo-voice.mp4"
echo "built $OUT/ghostboard-demo-voice.mp4 with $n recorded lines and captions"
