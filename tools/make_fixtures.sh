#!/bin/bash
# Generates the small media files the tests use. Every video frame shows its own
# number as twelve black or white bars, so a test can tell exactly which one it got.
# Usage: make_fixtures.sh OUTDIR
set -e
OUT="$1"; mkdir -p "$OUT"
VERSION="$(sha1sum < "$0")" # made again whenever this script changes
[ "$(cat "$OUT/.done" 2>/dev/null)" = "$VERSION" ] && exit 0
BARS="geq=lum='if(mod(floor(N/pow(2,floor(X/(W/12)))),2),235,16)':cb=128:cr=128"
v() { echo "color=black:s=${1}:r=${2}:d=${3},format=yuv420p,$BARS"; }
TONE="aevalsrc='0.5*sin(2*PI*440*t)|0.25*sin(2*PI*660*t)':s=48000"
CLICK="aevalsrc='if(lt(mod(t,1),0.01),0.8*sin(2*PI*1000*t),0)':s=44100"
ff() { ffmpeg -hide_banner -loglevel error -y "$@"; }
ff -f lavfi -i "$(v 320x180 30 10)" -f lavfi -i "$CLICK:d=10" -c:v mpeg4 -bf 2 -g 50 -q:v 3 -c:a aac -b:a 160k "$OUT/bframes.mp4" &
ff -f lavfi -i "$(v 320x180 30000/1001 6)" -c:v libopenh264 -b:v 1M -g 60 "$OUT/h264_2997.mp4" &
ff -f lavfi -i "$(v 320x180 60 4)" -c:v libvpx-vp9 -deadline realtime -cpu-used 8 -b:v 1M -g 120 "$OUT/vp9_60.webm" &
ff -f lavfi -i "$(v 320x180 25 4)" -c:v ffv1 -pix_fmt yuv420p10le "$OUT/ten_bit.mkv" &
wait
ff -f lavfi -i "color=red:s=320x180:r=30:d=2,format=yuva444p10le,geq=lum='lum(X,Y)':cb='cb(X,Y)':cr='cr(X,Y)':a='if(lt(X,W/2),1023,0)'" -c:v prores_ks -profile:v 4444 "$OUT/alpha.mov" &
ff -f lavfi -i "$TONE:d=20" -c:a pcm_s16le "$OUT/tone.wav" &
ff -f lavfi -i "$TONE:d=20" -c:a libmp3lame -b:a 192k "$OUT/tone.mp3" &
ff -f lavfi -i "$TONE:d=20" -c:a aac -b:a 192k "$OUT/tone.m4a" &
wait
ff -f lavfi -i "color=0x204080:s=640x360:r=30:d=3,drawbox=x=0:y=0:w=320:h=180:color=0xE0C020:t=fill" -c:v mpeg4 -q:v 2 "$OUT/corner.mp4" &
ff -f lavfi -i "color=0x00D000:s=320x180:r=30:d=2,drawbox=x=100:y=50:w=120:h=80:color=0xD02020:t=fill" -c:v ffv1 -pix_fmt yuv444p "$OUT/green.mkv" &
ff -f lavfi -i "color=white:s=8x4:d=0.04,format=rgb24,geq=r='if(lt(X,4),255,0)':g='if(lt(Y,2),255,0)':b=0" -frames:v 1 "$OUT/still.png" &
ff -i "$OUT/tone.m4a" -c:a pcm_f32le "$OUT/tone_m4a.wav" &
ff -i "$OUT/tone.mp3" -c:a pcm_f32le "$OUT/tone_mp3.wav" &
printf 'not a video' > "$OUT/broken.mp4"
wait
ff -display_rotation 90 -i "$OUT/corner.mp4" -c copy "$OUT/rotated.mp4"
ff -i "$OUT/rotated.mp4" -frames:v 1 "$OUT/rotated_ref.png"
# A colourful picture for judging effects by eye and for comparing before and after.
ff -f lavfi -i "gradients=s=960x540:c0=0x10182a:c1=0xf08a4b:c2=0x4bb8f0:c3=0xf4e4c0:nb_colors=4:x0=0:y0=0:x1=960:y1=540:d=0.04,drawbox=x=330:y=150:w=300:h=260:color=0xc83c50:t=fill,drawbox=x=420:y=210:w=120:h=120:color=0xffffff:t=fill,drawgrid=w=96:h=108:t=2:c=0x00000060" -frames:v 1 "$OUT/scene_a.png" &
ff -f lavfi -i "testsrc2=s=960x540:d=0.04" -frames:v 1 "$OUT/scene_b.png" &
wait
# Large, with a single keyframe: the hardest case for playback.
ff -f lavfi -i "$(v 320x180 30 6),scale=3840:2160:flags=neighbor" -c:v libopenh264 -b:v 12M -g 1000 "$OUT/uhd.mp4"
echo "$VERSION" > "$OUT/.done"
