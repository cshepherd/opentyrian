"""int16.py src/FILE.c...: comparisons, divisions, right shifts and widenings that are
signed with a desktop's 32-bit int and unsigned with FGX's 16-bit one: where a
Uint16 meets an int.  Most are harmless; one whose value can be negative is a bug,
as `this_player->x - *mouseX_ > 0' was in the linked ships' gun.  Reads clang's
syntax trees for a 16-bit and a 32-bit target."""
import json,subprocess,sys,os
os.chdir(os.environ['TYR_SRC']); T=os.environ['TYR_BUILD']+'/toolchain/include'
F=['-std=gnu99','-fsyntax-only','-D__FGX__','-DTARGET_UNIX','-DWITH_NETWORK','-DTYR_TIMING','-DTYR_CARD','-DTYR_NODRAW','-DNDEBUG','-DTYRIAN_DIR="x"','-include','fgx/port/fgx_port.h','-Ifgx/port','-Ifgx/port/include','-Isrc','-nostdinc','-isystem',T,'-w','-ferror-limit=0','-fsigned-char','-fno-builtin']
def dump(target,f):
    p=subprocess.run(['clang','--target='+target]+F+['-Xclang','-ast-dump=json',f],capture_output=True)
    return json.loads(p.stdout)
def ty(n):
    t=n.get('type',{}); return t.get('desugaredQualType',t.get('qualType','')).replace('const ','').replace('volatile ','')
def walk(root,main):
    out={}; st={'file':None,'line':0}
    def loc(l):
        l=l.get('expansionLoc',l)
        if 'file' in l: st['file']=l['file']
        if 'line' in l: st['line']=l['line']
        return st['file'],st['line'],l.get('offset')
    def go(n,fn):
        if not isinstance(n,dict): return
        a=b=None
        if 'loc' in n and n['loc']: loc(n['loc'].get('spellingLoc',{})) if 'spellingLoc' in n['loc'] else None; loc(n['loc'])
        r=n.get('range')
        if r:
            for k in('begin','end'):
                if r.get(k):
                    if 'spellingLoc' in r[k]: loc(r[k]['spellingLoc'])
                    x=loc(r[k])
                    if k=='begin': a=x
                    else: b=x
        k=n.get('kind')
        if k=='FunctionDecl': fn=n.get('name')
        if k in('BinaryOperator','CompoundAssignOperator') and a and b:
            i=n['inner']; op=n['opcode']
            out.setdefault((a[0],a[1],a[2],b[2],op),(op,ty(i[0]),ty(n),n.get('computeLHSType',{}).get('qualType'),fn,i))
        elif k=='ImplicitCastExpr' and n.get('castKind') in('IntegralCast','IntegralToFloating') and a and b:
            out.setdefault((a[0],a[1],a[2],b[2],'cast '+ty(n)),('cast',ty(n['inner'][0]),ty(n),None,fn,n['inner']))
        for c in n.get('inner',[]): go(c,fn)
    go(root,None)
    return out
U={'unsigned int','unsigned short'}
for f in sys.argv[1:]:
    a=walk(dump('msp430',f),f); b=walk(dump('i386-none-elf',f),f); lines=open(f,errors='replace').read().split('\n'); seen=set()
    for k,v in a.items():
        if k not in b or k[0]!=f: continue
        w=b[k]; op=v[0]
        def bad(x,y): return x=='unsigned int' and y=='int'
        hit=False
        if op in('<','>','<=','>=','/','%','>>'): hit=bad(v[1],w[1])
        elif op in('/=','%=','>>='): hit=v[3]=='unsigned int' and w[3]=='int'
        elif op=='cast': hit=bad(v[1],w[1]) and v[2] in('long','unsigned long','float','double','long long')
        if not hit: continue
        txt=lines[k[1]-1].strip()
        if (k[1],op) in seen: continue
        seen.add((k[1],op)); print('%s:%d %s [%s] %s'%(f,k[1],v[4],op if op!='cast' else 'to '+v[2],txt[:170]))
