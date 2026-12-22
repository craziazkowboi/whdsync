#!/usr/bin/env python3
"""Turns a 68000 ELF program linked with "-Ttext=0 --emit-relocs" into an
AmigaDOS executable (one code hunk, plus the list of addresses to relocate).

    elf2amiga.py program.elf A314RetroplayGUI
"""
import struct, sys

def main():
    src, dst = sys.argv[1], sys.argv[2]
    d = open(src, "rb").read()
    if d[:6] != b"\x7fELF\x01\x02" or struct.unpack(">H", d[18:20])[0] != 4:
        sys.exit("not a big-endian m68k ELF file")
    if struct.unpack(">I", d[24:28])[0] != 0:
        sys.exit("the program does not begin with its first instruction (_start must be at 0)")
    shoff, = struct.unpack(">I", d[32:36])
    shentsize, shnum, _ = struct.unpack(">HHH", d[46:52])
    secs = [struct.unpack(">10I", d[shoff+i*shentsize:shoff+i*shentsize+40]) for i in range(shnum)]
    ALLOC = 2
    size = max(s[3] + s[5] for s in secs if s[2] & ALLOC and s[1] in (1, 8))
    filled = max(s[3] + s[5] for s in secs if s[2] & ALLOC and s[1] == 1)
    image = bytearray((filled + 3) & ~3)
    for s in secs:
        if s[2] & ALLOC and s[1] == 1:
            image[s[3]:s[3]+s[5]] = d[s[4]:s[4]+s[5]]
    relocs = []
    for s in secs:
        if s[1] != 4 or not secs[s[7]][2] & ALLOC:
            continue
        symtab = secs[s[6]]
        for o in range(s[4], s[4]+s[5], 12):
            where, info, add = struct.unpack(">IIi", d[o:o+12])
            kind, sym = info & 0xFF, info >> 8
            shndx, = struct.unpack(">H", d[symtab[4]+sym*16+14:symtab[4]+sym*16+16])
            if kind == 1:                       # R_68K_32: an address
                if shndx != 0xFFF1:             # (absolute symbols don't move)
                    relocs.append(where)
            elif kind not in (0, 4, 5, 6):      # PC-relative ones need nothing
                sys.exit("relocation type %d at %#x is not supported" % (kind, where))
    out = bytearray()
    L = lambda *v: out.extend(struct.pack(">%dI" % len(v), *v))
    L(0x3F3, 0, 1, 0, 0, (size + 3) // 4)       # header: one hunk, with room for bss
    L(0x3E9, len(image) // 4)
    out += image
    if relocs:
        L(0x3EC)
        L(len(relocs), 0, *sorted(relocs))
        L(0)
    L(0x3F2)
    open(dst, "wb").write(out)
    print("%s: %d bytes, %d in memory, %d relocations" % (dst, len(out), size, len(relocs)))
main()
