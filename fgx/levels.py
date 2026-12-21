#!/usr/bin/env python3
"""fgx Phase 0: every Tyrian level's background layers cut into the card's 16x16 tiles.

Reads tyrianN.lvl and shapesX.dat the way JE_loadMap does (src/tyrian2.c), renders
each layer's whole map, cuts it on a fixed 16x16 grid (the card's layer scroll is
per pixel, so the grid never moves relative to the map), and counts distinct tiles
with and without the card's flip bits.  Also the most distinct tiles any window
of the screen's height needs, and new tiles per 16-pixel row as the map scrolls.

usage: levels.py DATADIR [--csv OUT]
"""
import hashlib, struct, sys, os, csv

TW, TH = 24, 28
LAYERS = [(14, 300, 72), (14, 600, 71), (15, 600, 70)]   # width, rows, tiles
SCREEN_ROWS = 184 // 16 + 2                              # 16-px rows on screen, with a partial at each edge


def u16(b, o): return struct.unpack_from('<H', b, o)[0]
def u32(b, o): return struct.unpack_from('<I', b, o)[0]


def read_shapes(path):
    d = open(path, 'rb').read()
    out, o = [], 0
    for _ in range(600):
        blank = d[o] != 0; o += 1
        if blank:
            out.append((True, bytes(TW * TH)))
        else:
            out.append((False, d[o:o + TW * TH])); o += TW * TH
    return out


def levels_in(datadir, ep):
    d = open(os.path.join(datadir, 'tyrian%d.lvl' % ep), 'rb').read()
    n = u16(d, 0)
    pos = [u32(d, 2 + 4 * i) for i in range(n)]
    for k in range(n // 2):
        o = pos[2 * k]
        mapf, shapef = chr(d[o]), chr(d[o + 1]); o += 2
        mapx = [u16(d, o + 2 * i) for i in range(3)]; o += 6
        nen = u16(d, o); o += 2 + 2 * nen
        nev = u16(d, o); o += 2 + 11 * nev
        mapsh = [struct.unpack_from('>128H', d, o + 256 * i) for i in range(3)]; o += 768
        maps = []
        for (w, rows, _) in LAYERS:
            maps.append(d[o:o + w * rows]); o += w * rows
        yield dict(ep=ep, num=k + 1, shapefile=shapef, mapx=mapx, mapsh=mapsh, maps=maps, events=nev)


def layer_tiles(lv, shapes, li):
    """tile pixels for map byte values, None where the layer draws nothing (as JE_loadMap)."""
    ref = {}
    for x in range(72):
        z = lv['mapsh'][li][x]
        if z == 0 or z > 600:
            continue
        blank, px = shapes[z - 1]
        if li == 0:
            ref[x] = px
        elif li == 1:
            ref[x] = None if (x == 71 or blank) else px
        else:
            ref[x] = None if (x >= 70 or blank) else px
    return ref


def flips(cell):
    rows = [cell[i * 16:(i + 1) * 16] for i in range(16)]
    h = b''.join(r[::-1] for r in rows)
    v = b''.join(rows[::-1])
    hv = b''.join(r[::-1] for r in rows[::-1])
    return min(cell, h, v, hv)


def analyse_layer(lv, shapes, li):
    w, rows, _ = LAYERS[li]
    ref = layer_tiles(lv, shapes, li)
    m = lv['maps'][li]
    used = [r for r in range(rows) if any(ref.get(m[r * w + c]) is not None for c in range(w))]
    if not used:
        return None
    r0, r1 = min(used), max(used) + 1
    W, H = w * TW, (r1 - r0) * TH
    pix = bytearray(W * H)
    for r in range(r0, r1):
        for c in range(w):
            t = ref.get(m[r * w + c])
            if t is None:
                continue
            for y in range(TH):
                o = ((r - r0) * TH + y) * W + c * TW
                pix[o:o + TW] = t[y * TW:(y + 1) * TW]
    cw, ch = (W + 15) // 16, (H + 15) // 16
    grid = []                      # per 16-px row: list of tile keys (None = empty)
    distinct, distinct_f = set(), set()
    for cy in range(ch):
        row = []
        for cx in range(cw):
            cell = bytearray(256)
            for y in range(16):
                sy = cy * 16 + y
                if sy >= H:
                    break
                sx = cx * 16
                seg = pix[sy * W + sx: sy * W + min(sx + 16, W)]
                cell[y * 16:y * 16 + len(seg)] = seg
            cell = bytes(cell)
            if not any(cell):
                row.append(None)
                continue
            k = hashlib.blake2b(cell, digest_size=8).digest()
            kf = hashlib.blake2b(flips(cell), digest_size=8).digest()
            distinct.add(k); distinct_f.add(kf)
            row.append(kf)
        grid.append(row)
    # most distinct tiles in any screen-high window, and new tiles per scrolled row
    peak_window, new_per_row = 0, []
    seen = set()
    for top in range(len(grid) - 1, -1, -1):          # levels scroll from the bottom of the map up
        win = set(k for r in grid[top:top + SCREEN_ROWS] for k in r if k)
        peak_window = max(peak_window, len(win))
        new = set(k for k in grid[top] if k) - seen
        new_per_row.append(len(new))
        seen |= new
    nonempty = sum(1 for r in grid for k in r if k)
    return dict(rows=r1 - r0, cells=cw * ch, nonempty=nonempty, distinct=len(distinct),
                distinct_flip=len(distinct_f), peak_window=peak_window,
                max_new_row=max(new_per_row), mean_new_row=sum(new_per_row) / len(new_per_row),
                src_tiles=len([v for v in ref.values() if v is not None]))


def main():
    datadir = sys.argv[1]
    out = sys.argv[sys.argv.index('--csv') + 1] if '--csv' in sys.argv else None
    shapes_cache = {}
    rows = []
    for ep in (1, 2, 3, 4):
        if not os.path.exists(os.path.join(datadir, 'tyrian%d.lvl' % ep)):
            continue
        for lv in levels_in(datadir, ep):
            sf = lv['shapefile'].lower()
            p = os.path.join(datadir, 'shapes%s.dat' % sf)
            if not os.path.exists(p):
                continue
            if sf not in shapes_cache:
                shapes_cache[sf] = read_shapes(p)
            res = [analyse_layer(lv, shapes_cache[sf], li) for li in range(3)]
            row = dict(ep=lv['ep'], lvl=lv['num'], shapes=sf)
            tot = 0
            for li, r in enumerate(res):
                for k in ('src_tiles', 'distinct', 'distinct_flip', 'peak_window', 'max_new_row', 'mean_new_row'):
                    row['L%d_%s' % (li + 1, k)] = (round(r[k], 2) if isinstance(r[k], float) else r[k]) if r else 0
                tot += r['distinct_flip'] if r else 0
            row['all_distinct_flip'] = tot
            row['all_peak_window'] = sum((r['peak_window'] if r else 0) for r in res)
            rows.append(row)
            print(row['ep'], row['lvl'], sf, 'L1 %s L2 %s L3 %s' % tuple(
                ('%d/%d win%d' % (r['distinct_flip'], r['distinct'], r['peak_window']) if r else '-') for r in res),
                'total', tot, flush=True)
    if out:
        with open(out, 'w', newline='') as f:
            w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
            w.writeheader(); w.writerows(rows)


if __name__ == '__main__':
    main()


def analyse_dump(path):
    """a level dumped by opentyrian-trace (TYR_LEVELDIR): same analysis, exact level."""
    d = open(path, 'rb').read()
    o, maps, tiles = 0, [], []
    for (w, rows, nt) in LAYERS:
        maps.append(d[o:o + w * rows]); o += w * rows
        tiles.append([d[o + k * 672:o + (k + 1) * 672] for k in range(nt)]); o += nt * 672
    res = []
    for li in range(3):
        fake_shapes = [(False, t) for t in tiles[li]] + [(True, bytes(672))] * (600 - len(tiles[li]))
        lv = dict(maps=maps, mapsh=[[0] * 128 for _ in range(3)])
        lv['mapsh'][li] = [k + 1 if k < len(tiles[li]) else 0 for k in range(128)]
        res.append(analyse_layer(lv, fake_shapes, li))
    return res
