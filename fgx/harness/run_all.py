#!/usr/bin/env python3
"""Run fcc fixture binaries on FGX (main repo's system) in chunks; compare to oracle.json.
usage: run_all.py [--chunk N] [--names a,b,...] [--out results.json]"""
import argparse, glob, json, os, re, subprocess, sys, shutil
T = os.path.expanduser('~/Desktop/work/fgx-tyrian/toolchain/tests')
MAIN = os.path.expanduser('~/Desktop/work/fgx')
S = '/tmp/scratch/tyr/rt'
RUN = '/tmp/scratch/run.sh'
ap = argparse.ArgumentParser(); ap.add_argument('--chunk', type=int, default=60)
ap.add_argument('--names', default=''); ap.add_argument('--out', default=S + '/results.json')
a = ap.parse_args()
oracle = json.load(open(os.environ.get('ORACLE', T + '/oracle.json')))
bins = {}
for b in sorted(glob.glob(T + '/*/*.expected.bin')):
    n = os.path.basename(b)[:-len('.expected.bin')]
    bins.setdefault(n, b)
names = a.names.split(',') if a.names else [n for n in bins if n in oracle]
results = json.load(open(a.out)) if os.path.exists(a.out) and not a.names else {}
todo = [n for n in names if n not in results]
man = MAIN + '/tools/mame_test/tests/tyrfcc.json'
for c in range(0, len(todo), a.chunk):
    chunk = todo[c:c + a.chunk]
    stage_dir = S + '/stage'; shutil.rmtree(stage_dir, ignore_errors=True); os.makedirs(stage_dir)
    stage = []; script = [': > /root/rc.txt']
    for i, n in enumerate(chunk):
        h = '%s/t%d' % (stage_dir, i); shutil.copy(bins[n], h)
        stage.append({'host': h, 'prodos_dir': '/FGX/ROOT', 'name': 't%d' % i})
        script.append('chmod 755 /root/t%d' % i)
        script.append('/root/t%d > /dev/null 2>&1 < /dev/null; echo "=R %s $?" >> /root/rc.txt' % (i, n))
    open(stage_dir + '/rt.sh', 'w').write('\n'.join(script) + '\nsync\n')
    stage.append({'host': stage_dir + '/rt.sh', 'prodos_dir': '/FGX/ROOT', 'name': 'rt.sh'})
    d = json.load(open(man)); d['stage_files'] = stage; d['timeout_s'] = 60 + 6 * len(chunk)
    json.dump(d, open(man, 'w'), indent=1)
    p = subprocess.run(['sh', RUN, 'tyrfcc'], env=dict(os.environ, FGX_MAME_A2CFG='7'),
                       capture_output=True, text=True)
    rc = subprocess.run(['python3', 'tools/fgxfs.py', 'cat', '/tmp/fgx_test_tyrfcc/fgxroot.fs', '/root/rc.txt'],
                        cwd=MAIN, capture_output=True, text=True).stdout
    got = {}
    for ln in rc.splitlines():
        m = re.match(r'^=R (\S+) (\d+)$', ln)
        if m: got[m.group(1)] = int(m.group(2))
    for n in chunk: results[n] = got.get(n, None)
    json.dump(results, open(a.out, 'w'), indent=0)
    bad = [n for n in chunk if results[n] != oracle[n]]
    print('chunk %d-%d: %d/%d ran, %d mismatch %s' % (c, c + len(chunk), len(got), len(chunk), len(bad), bad[:8]), flush=True)
allbad = {n: (results.get(n), oracle[n]) for n in names if results.get(n) != oracle[n]}
print('TOTAL %d run, %d mismatch' % (len(names), len(allbad)))
for n, v in list(allbad.items())[:40]: print('  ', n, 'got', v[0], 'want', v[1])
