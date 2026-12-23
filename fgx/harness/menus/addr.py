import sys
sys.path.insert(0,'/Users/me/Desktop/work/opentyrian/fgx/harness');import hwprof
g=hwprof.segments('/tmp/scratch/tyr/ld_'+sys.argv[1]);B={'seg0':0x70,'seg2':0x71,'seg3':0x72,'seg4':0x73,'seg5':0x74,'seg6':0x75,'seg7':0x76}
for s,(a,x,_) in g.items():
    for i,n in zip(a,x):
        if n in sys.argv[2:]:print('%06x'%(B[s]<<16|i) + ('' if len(sys.argv)==3 else ' '+n))
