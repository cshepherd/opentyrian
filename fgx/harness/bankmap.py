"""bankmap.py LD_DIR FILE: {bank: segment} of a GSCACHE file: the banks whose
instructions start where the listing's do.  The first is env.sh's TYR_BANK."""
import struct,os,sys
from collections import defaultdict
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)));import hwprof
def bankmap(segs,f):
    B=defaultdict(set)
    for r in struct.iter_unpack('<14I',open(f,'rb').read()): B[r[0]>>16].add(r[0]&65535)
    out={}
    for b,o in B.items():
        best=max((sum(x in code for x in o)/len(o),s) for s,(_,_,code) in segs.items())
        if best[0]>.95 and len(o)>20: out[b]=best[1]
    return out
if __name__=="__main__": print({"%02x"%k:v for k,v in sorted(bankmap(hwprof.segments(sys.argv[1]),sys.argv[2]).items())})
