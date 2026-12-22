#!/usr/bin/env bash
# Builds A314RetroplayGUI, the Amiga program in the main folder, on Linux.
#
#   sudo apt install gcc-m68k-linux-gnu python3
#   amiga/build.sh /path/to/NDK_3.x/Include_H
#
# The folder is the one of the NDK (3.2, or 3.9 with the "sfdc" gcc headers)
# that holds exec/, dos/, inline/ and proto/. Everything after it is passed
# to the compiler. The result runs on a 68000 with Kickstart 1.2 or later.
# start.c is what an Amiga compiler's start-up code would be, calls.s what
# amiga.lib would be, and elf2amiga.py turns the result into an Amiga program.
# If the source calls something new, add it to calls.s in the same way.
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
ndk="${1:?usage: amiga/build.sh /path/to/NDK/Include_H}"; shift
out="${OUT:-$here/../A314RetroplayGUI}"
tmp="$(mktemp -d)"; trap 'rm -r "$tmp"' EXIT
m68k-linux-gnu-gcc -std=gnu89 -m68000 -mstrict-align -fno-store-merging -Os -fno-pic -no-pie -ffreestanding -nostdlib \
    -D_NO_INLINE -fomit-frame-pointer -fno-asynchronous-unwind-tables -fno-stack-protector \
    -fno-tree-loop-distribute-patterns -fno-strict-aliasing -fno-toplevel-reorder \
    -include "$here/start.h" -isystem "$ndk" -Wall -Wno-pointer-sign -Wno-unused-function -Wno-main -Wno-array-bounds \
    -Wl,--emit-relocs,-Ttext=0,--build-id=none,-N,--no-warn-rwx-segments,-e,_start \
    "$@" -o "$tmp/gui.elf" "$here/start.c" "$here/calls.s" "$here/../a314_retroplay_gui.c"
python3 "$here/elf2amiga.py" "$tmp/gui.elf" "$out"
# What it was built from, so that the tests can tell when it is out of date.
[ -n "${OUT:-}" ] || cat "$here/../a314_retroplay_gui.c" "$here/start.c" "$here/calls.s" | cksum > "$here/built_from.cksum"
[ -z "${KEEP_ELF:-}" ] || cp "$tmp/gui.elf" "$KEEP_ELF"
