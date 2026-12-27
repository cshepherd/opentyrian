#!/usr/bin/env python3
"""mkcard.py TYRIAN21 OUT: card.dat, the game's pictures as the A2FPGA card has them in its memory, for the game's
directory on FGX.  From an SD card in the card's own slot they go there without the IIgs (FIOCARD, mmc(4)), in whole
blocks of 1,024 bytes; so everything here begins at one.  fgx/port/fgx_card.c reads it.

block 0   "TyG1", how many sets of background tiles, how many sheets, 2 bytes each;
          a set: its letter, 0, its block, how many cells;
          a sheet: its block, how many patterns, and to know it by, entries 1/4, 1/2 and last of its table of offsets
a set     600 numbers, 2 blocks: 0 for a blank shape, or which cell it is, from 1;
          then the cells, 24x28 in rows of 32, a block each
a sheet   its patterns that are not empty, in order, 12x14 in tiles of 16x16, four to a block"""
import glob, os, struct, sys

D, OUT = sys.argv[1:3]
u16 = lambda b, o: struct.unpack_from("<H", b, o)[0]
pad = lambda b, n: b + bytes(-len(b) % n)
name = lambda f: os.path.basename(f).lower()


def cells(path):
    d, o, table, out = open(path, "rb").read(), 0, [], bytearray()
    for _ in range(600):
        blank = d[o] != 0
        o += 1
        table.append(0 if blank else len(out) // 1024 + 1)
        if not blank:
            for y in range(28):
                out += d[o + y * 24:o + y * 24 + 24] + bytes(8)
            out += bytes(128)
            o += 672
    return pad(struct.pack("<600H", *table), 2048), bytes(out)


def pattern(d, p):
    """as decode1() has it"""
    t, y = bytearray(256), 0
    while d[p] != 0x0F:
        n = d[p] >> 4
        y += d[p] & 0x0F
        p += 1
        if y >= 240:
            break
        if n == 0:
            y += 4
        for _ in range(n):
            t[y] = d[p]
            y += 1
            p += 1
    return bytes(t)


def sheet(d):
    n = u16(d, 0) // 2
    out = b"".join(pattern(d, u16(d, 2 * i)) for i in range(n) if d[u16(d, 2 * i)] != 0x0F)
    return (len(out) // 256, u16(d, 2 * (n // 4)), u16(d, 2 * (n // 2)), u16(d, 2 * (n - 1))), pad(out, 1024)


files = {name(f): f for f in glob.glob(os.path.join(glob.escape(D), "*"))}
sets = [(n[6], *cells(files[n])) for n in sorted(files) if n.startswith("shapes") and n.endswith(".dat")]
shp = open(files["tyrian.shp"], "rb").read()
at = [struct.unpack_from("<I", shp, 2 + 4 * i)[0] for i in range(u16(shp, 0))] + [len(shp)]
sheets = [sheet(shp[at[i]:at[i + 1]]) for i in range(7, 12)]
sheets += [sheet(open(files[n], "rb").read()) for n in sorted(files) if n.startswith("newsh") and n.endswith(".shp")]
seen = {}
for k, t in sheets:                   # the same sheet twice is as good as once
    if seen.setdefault(k[1:], t) != t:
        sys.exit("two sheets look alike: %s" % (k,))
head, body, block = bytearray(struct.pack("<4sHH", b"TyG1", len(sets), len(seen))), bytearray(), 1
for c, table, pics in sets:
    head += struct.pack("<BBHH", ord(c), 0, block, len(pics) // 1024)
    body += table + pics
    block = 1 + len(body) // 1024
done = set()
for k, t in sheets:
    if k[1:] not in done:
        done.add(k[1:])
        head += struct.pack("<5H", block, *k)
        body += t
        block = 1 + len(body) // 1024
assert len(head) <= 1024
open(OUT, "wb").write(pad(head, 1024) + body)
print("%s: %d sets, %d cells; %d sheets, %d patterns; %d KB" % (OUT, len(sets), sum(len(p) // 1024 for _, _, p in sets),
      len(seen), sum(k[0] for k, _ in sheets), block))
