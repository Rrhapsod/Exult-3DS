#!/bin/bash
# make-cia.sh <build folder> <output.cia>
# Packs the program and its data files. Needs bannertool and makerom in the PATH.
set -e
here=$(cd "$(dirname "$0")" && pwd)
build=$(cd "$1" && pwd)
out=$2
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

mkdir -p "$tmp/romfs/data"
cp "$build"/data/*.flx "$tmp/romfs/data/"
"${DEVKITARM:?}/bin/arm-none-eabi-strip" -o "$tmp/exult.elf" "$build/exult"

cp "$here/app.rsf" "$tmp/app.rsf"
root=$tmp/romfs
if command -v cygpath > /dev/null; then root=$(cygpath -m "$root"); fi
printf "RomFs:\n  RootPath: %s\n" "$root" >> "$tmp/app.rsf"

# The banner needs a sound: one second of silence.
perl -e 'binmode STDOUT; my $n=88200; print "RIFF",pack("V",36+$n),"WAVEfmt ",pack("VvvVVvv",16,1,2,22050,88200,4,16),"data",pack("V",$n),"\0"x$n' > "$tmp/silence.wav"
bannertool makebanner -i "$here/banner.png" -a "$tmp/silence.wav" -o "$tmp/banner.bnr"
bannertool makesmdh -s "Exult" -l "Exult - Ultima VII engine" -p "Unofficial 3DS port" -i "$here/icon.png" -o "$tmp/exult.smdh"

# One package for every model: 64 MB on the original ones; 124 MB, 804 MHz and L2 cache on the New ones.
makerom -f cia -o "$out" -target t -exefslogo -elf "$tmp/exult.elf" -icon "$tmp/exult.smdh" \
	-banner "$tmp/banner.bnr" -rsf "$tmp/app.rsf" -DTITULO=Exult -DCODIGO=CTR-P-EXUN -DID=0xF7A10 \
	-DMODO_NEW=124MB -DCPU=804MHz -DL2=true
