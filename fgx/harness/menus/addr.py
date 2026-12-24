import os,sys
sys.path.insert(0,os.environ['TYR_HARNESS']);import hwprof
g=hwprof.segments(os.environ['TYR_WORK']+'/ld_'+sys.argv[1]);B={s:int(os.environ.get('TYR_BANK','70'),16)+i for i,s in enumerate(('seg0','seg2','seg3','seg4','seg5','seg6','seg7'))}
for s,(a,x,_) in g.items():
    for i,n in zip(a,x):
        if n in sys.argv[2:]:print('%06x'%(B[s]<<16|i) + ('' if len(sys.argv)==3 else ' '+n))
