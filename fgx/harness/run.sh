#!/bin/sh
# run.sh TEST...: a run of FGX's MAME harness with env.sh's settings; A2CFG=5 is a 12 MHz TransWarp, the default 7 one of 16 MHz
# SD=1: started from an SD card in the A2FPGA card's slot, the only disk card.dat goes to the card from
export FGX_ALLOW_STALE=1 FGX_MAME_A2CFG=${A2CFG:-7}
cd "${TYR_FGX:?source env.sh first}" && python3 - "$SD" "$@" <<'P' && python3 tools/mame_test/run.py --headless --no-state --fresh "$@"
import json, sys
for t in sys.argv[2:]:
    f = "tools/mame_test/tests/%s.json" % t; j = json.load(open(f)); j.pop("sd_card", None)
    if sys.argv[1]: j["sd_card"] = True
    json.dump(j, open(f, "w"), indent=1)
P
rc=$?
# what the test wrote is on the SD card: to where the scripts look for it
[ -z "$SD" ] || for t in "$@"; do python3 - /tmp/fgx_test_$t <<'P'
import os, sys
sys.path.insert(0, "tools"); import fgxfs
d = sys.argv[1]; img = d + "/fgxroot.fs"
with open(d + "/sdcard.img", "rb") as f: f.seek(2048 * 512); b = f.read(32768000)
open(img, "wb").write(b); v = fgxfs.Volume(img); root = v.namei("/root"); out = d + "/extracted/root/"; os.makedirs(out, exist_ok=True)
for e in v.readdir(root):
    n, i = (e[1], e[0]) if isinstance(e[0], int) else (e[0], e[1]); n = n.decode() if isinstance(n, bytes) else n; ip = v.iget(i)
    if (ip.mode & 0o170000) == 0o100000 and n.endswith((".txt", ".bin")): open(out + n, "wb").write(v.read_file(ip))
P
done
exit $rc
