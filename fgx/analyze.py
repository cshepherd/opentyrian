#!/usr/bin/env python3
"""fgx Phase 0: per-frame card demand from an opentyrian-trace log.

For every presented gameplay frame: sprites after splitting into the card's legal
sizes (1-4 tiles of 16x16 each way), descriptors, the worst line's 16-pixel strips
(transparent padding included, as the RTL counts them), sprite patterns resident
and newly needed under an LRU cache, descriptors changed since the last frame,
layer scroll, palette entries, effects that read the screen, sound events and HUD
drawing.  Writes a per-frame CSV, a summary, and an anonymised replay trace
(sizes, positions, pattern numbers in first-use order; no pixels).

usage: analyze.py TRACE [--scale 1|2] [--cache TILES] [--frames OUT.csv]
                        [--replay OUT.txt] [--summary OUT.txt]
"""
import sys, collections, math

PF_X0, PF_W, PF_H = 24, 264, 184      # playfield inside game_screen
READS = {'sprblend', 'sprhvblend', 'sprdark', 's2blend', 's2dark', 'x2blend', 'x2dark', 'sp'}
RECOLOUR = {'sprhv', 's2filter', 'x2filter'}


def arg(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


def pct(v, p):
    if not v:
        return 0
    s = sorted(v)
    return s[min(len(s) - 1, int(math.ceil(p / 100 * len(s))) - 1)]


def split(w, h):
    """card sprites (tiles wide, tiles high, x offset, y offset) covering w x h."""
    out = []
    tw, th = math.ceil(w / 16), math.ceil(h / 16)
    for ty in range(0, th, 4):
        for tx in range(0, tw, 4):
            out.append((min(4, tw - tx), min(4, th - ty), tx * 16, ty * 16))
    return out


def main():
    path = sys.argv[1]
    scale = int(arg('--scale', '1'))
    cache_tiles = int(arg('--cache', '1400'))
    lru = collections.OrderedDict()   # pattern key -> tiles
    lru_tiles = 0
    seen_patterns = {}                # key -> anonymous id
    rows, replay = [], []
    prev_desc = collections.Counter()
    bgprev = {}
    sfx_ids = collections.Counter()
    cur = dict(objs=[], bg={}, pal=0, fx=set(), sfx=0, chan=0, hud=0, song=None, order=[], reads=0, recolour=0, gtext=0, text=0, shadowtext=0, hue=0, val=0, sfxch=set())

    def reset():
        return dict(objs=[], bg={}, pal=0, fx=set(), sfx=0, chan=0, hud=0, song=None, order=[], reads=0, recolour=0, gtext=0, text=0, shadowtext=0, hue=0, val=0, sfxch=set())

    for line in open(path, errors='replace'):
        t = line.split()
        if not t:
            continue
        if t[0] == 'S':
            kind, surf, sheet, idx = t[1], t[2], t[3], int(t[4])
            x, y, w, h, mod = (int(v) for v in t[5:10])
            if surf == 's':
                cur['hud'] += w * h
                continue
            if surf != 'g':
                continue
            # clip to the playfield
            if x + w <= PF_X0 or x >= PF_X0 + PF_W or y + h <= 0 or y >= PF_H:
                continue
            if sheet.startswith('T-1'):          # rectangles, pixels, gauges on the playfield
                cur['gtext'] += w * h
                if kind == 'sp':
                    cur['reads'] += 1
                    cur['objs'].append(('SP', x - PF_X0, y, 3, 3, 'sp'))
                continue
            if sheet.split('.')[0] in ('T0', 'T1', 'T2'):   # fonts: the card's text layer
                if kind == 'sprdark':
                    cur['shadowtext'] += 1
                else:
                    cur['text'] += 1
                continue
            if kind in READS:
                cur['reads'] += 1
            if kind in RECOLOUR:
                cur['recolour'] += 1
            base = kind.replace('blend', '').replace('dark', '').replace('filter', '').replace('hv', '')
            key = (sheet, idx, w, h, mod if kind in RECOLOUR else 0)
            cur['objs'].append((key, x - PF_X0, y, w, h, kind))
            if cur['order'] and cur['order'][-1][0] == 'spr':
                cur['order'][-1][1] += 1
            else:
                cur['order'].append(['spr', 1])
        elif t[0] == 'E':
            ev = t[1]
            if ev == 'BG':
                layer = t[2]
                vals = dict(zip(t[3::2], t[4::2]))
                cur['bg'][layer] = (int(vals['x']), int(vals['y']), int(vals['row']), int(vals['col']))
                cur['order'].append(['BG' + layer, 0])
            elif ev == 'ENEMYGRP':
                cur['order'].append(['E' + t[2], 0])
            elif ev == 'STAGE':
                cur['order'].append([t[2], 0])
            elif ev == 'PAL':
                cur['pal'] += int(t[4]) - int(t[3]) + 1
            elif ev == 'FX':
                if t[2] == 'JE_filterScreen':
                    if int(t[3]) != -99: cur['hue'] = 1; cur['fx'].add('hue_filter')
                    if int(t[4]) != -99: cur['val'] = 1; cur['fx'].add('value_filter')
                else:
                    cur['fx'].add(t[2])
            elif ev == 'SFX':
                cur['sfx'] += 1
                sfx_ids[int(t[2])] += 1
            elif ev == 'CHAN':
                cur['chan'] += 1
            elif ev == 'SONG':
                cur['song'] = int(t[2])
        elif t[0] == 'F':
            ingame = t[2] == '1'
            if not ingame:
                cur = reset()
                continue
            fno = int(t[1])
            # card sprites
            descs, strips = [], [0] * (PF_H * scale)
            new_tiles, frame_tiles, frame_keys = 0, 0, set()
            for key, x, y, w, h, kind in cur['objs']:
                W, H = w * scale, h * scale
                parts = split(W, H)
                ntiles = sum(a * b for a, b, _, _ in parts)
                if key not in frame_keys:
                    frame_keys.add(key)
                    frame_tiles += ntiles
                    if key in lru:
                        lru.move_to_end(key)
                    else:
                        lru[key] = ntiles; lru_tiles += ntiles; new_tiles += ntiles
                        while lru_tiles > cache_tiles:
                            _, n = lru.popitem(last=False); lru_tiles -= n
                for (a, b, ox, oy) in parts:
                    descs.append((key, x * scale + ox, y * scale + oy, a, b))
                    y0 = max(0, y * scale + oy); y1 = min(PF_H * scale, y * scale + oy + b * 16)
                    for yy in range(y0, y1):
                        strips[yy] += a
                if key not in seen_patterns:
                    seen_patterns[key] = len(seen_patterns)
            dc = collections.Counter(descs)
            dirty = sum((dc - prev_desc).values())
            prev_desc = dc
            # layer scroll in pixels per frame
            scroll = {}
            for layer, (bx, by, brow, bcol) in cur['bg'].items():
                L = layer[0]
                ypix = by - brow * 28
                xpix = bx - bcol * 24
                if L in bgprev:
                    scroll[L] = (abs(ypix - bgprev[L][0]), abs(xpix - bgprev[L][1]))
                bgprev[L] = (ypix, xpix)
            order = ' '.join(o[0] if o[0] != 'spr' else 'spr%d' % o[1] for o in cur['order'])
            rows.append(dict(frame=fno, descriptors=len(descs), objects=len(cur['objs']),
                             worst_line_strips=max(strips) if strips else 0,
                             frame_pattern_tiles=frame_tiles, new_pattern_tiles=new_tiles,
                             resident_tiles=lru_tiles, dirty_descriptors=dirty,
                             bg1_dy=scroll.get('1', (0, 0))[0], bg1_dx=scroll.get('1', (0, 0))[1],
                             bg2_dy=scroll.get('2', (0, 0))[0], bg3_dy=scroll.get('3', (0, 0))[0],
                             layers=''.join(sorted(set(k[0] for k in cur['bg']))),
                             bg2blend=int('2blend' in cur['bg']), palette_entries=cur['pal'],
                             screen_reads=cur['reads'], recoloured=cur['recolour'],
                             fx='|'.join(sorted(cur['fx'])), sfx=cur['sfx'], text_chars=cur['text'], text_shadows=cur['shadowtext'], hud_px=cur['hud'],
                             playfield_prims_px=cur['gtext'], order=order))
            replay.append('F %d L%s P%d S%d' % (fno, rows[-1]['layers'], cur['pal'], cur['sfx']) + ''.join(
                ' %d,%d,%d,%d,%d' % (seen_patterns[k], x, y, a, b) for (k, x, y, a, b) in descs))
            cur = reset()

    cols = list(rows[0].keys())
    if arg('--frames', None):
        with open(arg('--frames', None), 'w') as f:
            f.write(','.join(cols) + '\n')
            for r in rows:
                f.write(','.join(str(r[c]) for c in cols) + '\n')
    if arg('--replay', None):
        with open(arg('--replay', None), 'w') as f:
            f.write('# fgx tyrian replay v1: F frame Llayers Ppalette_entries Ssfx then pattern,x,y,tiles_w,tiles_h per card sprite (scale %d)\n' % scale)
            f.write('\n'.join(replay) + '\n')
    out = []
    out.append('trace %s  scale %d  cache %d tiles  frames %d' % (path, scale, cache_tiles, len(rows)))
    out.append('%-22s %8s %8s %8s %8s %8s' % ('per frame', 'median', 'p95', 'p99', 'max', 'mean'))
    for c in ['objects', 'descriptors', 'worst_line_strips', 'frame_pattern_tiles', 'new_pattern_tiles',
              'dirty_descriptors', 'bg1_dy', 'bg1_dx', 'bg2_dy', 'bg3_dy', 'palette_entries',
              'screen_reads', 'recoloured', 'sfx', 'text_chars', 'text_shadows', 'hud_px', 'playfield_prims_px']:
        v = [r[c] for r in rows]
        out.append('%-22s %8d %8d %8d %8d %8.1f' % (c, pct(v, 50), pct(v, 95), pct(v, 99), max(v), sum(v) / len(v)))
    out.append('distinct sprite patterns %d, %d tiles' % (len(seen_patterns),
               sum(sum(a * b for a, b, _, _ in split(k[2] * scale, k[3] * scale)) for k in seen_patterns if k != 'SP')))
    out.append('frames over 256 descriptors %d, over 64 strips on a line %d' % (
        sum(r['descriptors'] > 256 for r in rows), sum(r['worst_line_strips'] > 64 for r in rows)))
    out.append('layer sets: ' + ', '.join('%s %d' % kv for kv in collections.Counter(r['layers'] for r in rows).most_common()))
    out.append('sound effects: %d events, %d distinct samples: %s' % (sum(sfx_ids.values()), len(sfx_ids), ' '.join('%d:%d' % kv for kv in sorted(sfx_ids.items()))))
    out.append('bg2 blended frames %d' % sum(r['bg2blend'] for r in rows))
    out.append('effects: ' + ', '.join('%s %d' % kv for kv in collections.Counter(
        e for r in rows for e in r['fx'].split('|') if e).most_common()))
    out.append('draw orders (top 6):')
    for o, n in collections.Counter(r['order'] for r in rows).most_common(6):
        out.append('  %5d  %s' % (n, o))
    text = '\n'.join(out)
    print(text)
    if arg('--summary', None):
        open(arg('--summary', None), 'w').write(text + '\n')


if __name__ == '__main__':
    main()
