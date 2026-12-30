#!/bin/bash
# Rebuilds everything from your own two ROMs and checks it.
# usage: bash build.sh sonic.sms smb3.nes out-folder [video] [gearsystem=/path/to/gearsystem]
set -euo pipefail
[ $# -ge 3 ] || { sed -n 2,3p "$0"; exit 1; }
here=$(cd "$(dirname "$0")" && pwd); sonic=$(realpath "$1"); smb3=$(realpath "$2"); mkdir -p "$3"; out=$(realpath "$3"); shift 3
video=; gear=
for a in "$@"; do case $a in video) video=video;; gearsystem=*) gear=$(realpath "${a#gearsystem=}");; *) echo "unknown argument $a"; exit 1;; esac; done
sha() { local s; s=$(sha256sum "$1" | cut -d' ' -f1); if [ "$s" = "$2" ]; then echo "ok        $(basename "$1")"; else echo "DIFFERENT $(basename "$1") $s"; exit 1; fi; }
sum1() { [ "$(sha1sum "$1" | cut -d' ' -f1)" = "$2" ] || { echo "$1 is not the ROM this was made with (SHA-1 should be $2)"; exit 1; }; }
sum1 "$sonic" 6b9677e4a9abb37765d6db4658f4324251807e07
sum1 "$smb3" 6bd518e85eb46a4252af07910f61036e84b020d1
CXX=${CXX:-g++}; F="-O2 -std=c++17"; core="$here/core/z80.cpp $here/core/video.cpp"; b=$out/bin; mkdir -p "$b"

echo "== compile"
$CXX $F -o "$b/play" "$here/run/play.cpp" $core &
$CXX $F -o "$b/show" "$here/show/show.cpp" $core &
$CXX $F -o "$b/rec" "$here/nes/rec.cpp" &
$CXX $F -o "$b/per_read" "$here/crosscheck/per_read.cpp" $core &
wait

echo "== loader, from power-on"
python3 "$here/payload/mk.py" "$out/loader-test.bin"
cmp "$out/loader-test.bin" "$here/run/loader-test.bin"
"$b/play" "$sonic" "$here/run/run.txt" "$out/loader-test.bin"

echo "== SMB3 pictures"
tail -c 131072 "$smb3" > "$out/smb3-chr.bin"     # the graphics are the last 128 KB of the file
"$b/rec" "$smb3" "$here/nes/movie-1-1.txt" "$out/smb3.cap" "$out/smb3.fb" 13 2469
sha "$out/smb3.cap" 318d3f0c7dc58bf0aa065d52b3a097d74c5c17e3e1334387c02af5967e435db4

echo "== the show"
(cd "$here/payload" && python3 -B player.py "$out/player.bin")
"$b/show" "$sonic" "$here/run/run.txt" "$out/player.bin" "$out/smb3.cap" "$out/smb3.fb" "$out/smb3-chr.bin" "$out" $video
sha "$out/stream.bin" 8782d0ab30f09fb7fd75fd7e3f4f7ecc958575f4427b5cd68634a3ef4eca24cc

if [ -n "$gear" ]; then
  echo "== Gearsystem"
  "$b/per_read" "$sonic" "$here/run/run.txt" "$out/per-read.txt" "$out/loops-core.txt"
  g=$gear/src; mz=$(dirname "$(find "$gear" -name miniz.h | head -1)"); o=$out/gearsystem; mkdir -p "$o"
  { find "$g" -name '*.cpp' -o -name '*.c'; find "$gear" -name miniz.c; } | sort -u | xargs -P "$(nproc)" -I{} sh -c 'o="$1/$(basename "$2").o"; [ -f "$o" ] || case $2 in *.c) ${CC:-gcc} -O2 -w -I"$3" -I"$4" -c "$2" -o "$o";; *) '"$CXX"' -O2 -std=c++17 -w -I"$3" -I"$4" -c "$2" -o "$o";; esac' sh "$o" {} "$g" "$mz"
  for p in loops pictures; do $CXX $F -w -I"$g" -I"$mz" -o "$b/$p" "$here/crosscheck/$p.cpp" "$here/crosscheck/stub.cpp" "$o"/*.o & done; wait
  "$b/loops" "$sonic" "$out/per-read.txt" "$out/loader-test.bin" "$out/loops-gearsystem.txt" 59736 | grep -v -i "gearsystem\|load"
  if cmp "$out/loops-core.txt" "$out/loops-gearsystem.txt"; then echo "ok        all $(wc -l < "$out/loops-core.txt") game loops have the same memory in both"; else exit 1; fi
  "$b/pictures" "$sonic" "$out/per-read.txt" "$out/stream.bin" "$out/loops2.txt" 59736 "$out/marks.bin" "$out/pictures.bin" | grep "^picture\|^HIT\|^RAM"
fi
