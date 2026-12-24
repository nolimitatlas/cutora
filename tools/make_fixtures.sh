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
# For the analyses: movements, cuts and rhythms that are known exactly.
ff -f lavfi -i "color=gray:s=400x225:d=0.04,noise=alls=90:all_seed=5,scale=1600:900:flags=bicubic,format=yuv444p" -frames:v 1 "$OUT/detail.png"
ff -f lavfi -i "color=gray:s=60x60:d=0.04,noise=alls=100:all_seed=9,scale=120:120:flags=bicubic,format=yuv444p,lutyuv=y='clip(val+38,16,235)'" -frames:v 1 "$OUT/patch.png"
ff -loop 1 -r 30 -t 5 -i "$OUT/detail.png" -vf "format=yuv444p,rotate='0.02*sin(2*PI*2.3*t)':ow=iw:oh=ih,crop=640:360:x='400+60*t+24*sin(2*PI*3*t)':y='270+16*sin(2*PI*4.1*t)',scale,format=yuv420p" -c:v mpeg4 -q:v 2 "$OUT/shaky.mp4" &
ff -loop 1 -r 30 -t 5 -i "$OUT/detail.png" -loop 1 -r 30 -t 5 -i "$OUT/patch.png" -filter_complex "[0]format=yuv444p,crop=640:360:x='200+20*t':y=200[b];[b][1]overlay=x='60+80*t':y='120+60*sin(t*1.5)':format=yuv444,format=yuv420p" -c:v mpeg4 -q:v 2 "$OUT/object.mp4" &
ff -loop 1 -r 30 -t 1.5 -i "$OUT/detail.png" -f lavfi -t 2.2 -i "testsrc2=s=640x360:r=30" -f lavfi -t 1 -i "gradients=s=640x360:r=30:c0=0x10182a:c1=0xf08a4b:speed=0.05" -f lavfi -t 1.8 -i "mandelbrot=s=640x360:r=30" -filter_complex "[0]crop=640:360:x='100+200*t':y=100,format=yuv420p,setsar=1[a];[1]format=yuv420p,setsar=1[b];[2]format=yuv420p,setsar=1[c];[3]format=yuv420p,setsar=1[d];[a][b][c][d]concat=n=4" -c:v mpeg4 -q:v 3 "$OUT/cuts.mp4" &
ff -f lavfi -i "aevalsrc='if(between(t,1,2.5)+between(t,4,4.4)+between(t,6,8),0.4*sin(2*PI*300*t),0.0005*sin(2*PI*50*t))':s=48000:d=9" -c:a pcm_s16le "$OUT/gaps.wav" &
# 128 beats per minute from 0.7 s on: a drum on each beat, a quieter one between, a held chord
ff -f lavfi -i "aevalsrc='if(gt(t,0.7),0.7*sin(2*PI*70*t)*exp(-18*mod(t-0.7,0.46875))+0.12*(random(0)-0.5)*exp(-40*mod(t-0.7,0.234375))+0.05*sin(2*PI*330*t),0)':s=48000:d=20" -c:a pcm_s16le "$OUT/beat128.wav" &
ff -f lavfi -i "aevalsrc='(random(0)-0.5)*exp(-12*mod(t*(1+0.13*sin(t)),0.9))*(0.4+0.4*sin(t*0.7))':s=48000:d=12" -c:a pcm_s16le "$OUT/talk.wav" &
wait
# The same event from another device: starts 2.3456 s later, quieter, noisy, filtered
ff -ss 2.3456 -i "$OUT/talk.wav" -f lavfi -i "anoisesrc=a=0.02:r=48000:seed=3" -filter_complex "[0]volume=0.4,lowpass=5000[a];[a][1]amix=inputs=2:duration=first:normalize=0" -c:a pcm_s16le "$OUT/talk2.wav"
echo "$VERSION" > "$OUT/.done"
