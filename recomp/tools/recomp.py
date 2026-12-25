"""Static recompiler: 32-bit x86 LE executable -> C.
usage: recomp.py MAIN.EXE outdir hooks.txt
hooks.txt lines:  <hexaddr(link-time)> <c function name>      (replaces guest function)"""
import sys,os,struct,re
from le import LE
from capstone import *; from capstone.x86 import *
DELTA=0x400000       # objects are linked at 0x10000.. (would overlap DOS memory): relocate up
CS,DS=0x168,0x170
EXE,OUT,HOOKF=sys.argv[1:4]
e=LE(EXE)
mem=e.mem; code=e.objs[0]; CB,CE=code['base'],code['base']+code['size']
relsites={}
for at,t in e.relocs.items(): struct.pack_into('<I',mem,at,t+DELTA); relsites[at]=t
for at,k,ob,to in e.other:
    sel=CS if ob==1 else 0x178
    t=e.objs[ob-1]['base']+to
    if k==6: struct.pack_into('<IH',mem,at,t+DELTA,sel)
    elif k==5 or k==2: struct.pack_into('<H',mem,at,sel)
NORETURN={0x44a9d}
md=Cs(CS_ARCH_X86,CS_MODE_32); md.detail=True
hooks={}
patches={}
for l in open(HOOKF):
    l=l.split('#')[0].split()
    if not l: continue
    hooks[int(l[0],16)]=l[1]
for l in open(os.path.join(os.path.dirname(os.path.abspath(HOOKF)),'patches.txt')):
    l=l.split('#')[0].split(None,2)
    if l: patches[(int(l[0],16),l[1])]='((u32)%s)'%l[2].strip()
usedp=set(); CUR=[0]
# --- decode ---------------------------------------------------------------
cache={}
def dec(a):
    if a in cache: return cache[a]
    r=None
    if CB<=a<CE:
        for i in md.disasm(bytes(mem[a:a+16]),a,1): r=i
    cache[a]=r; return r
JCC={'jo','jno','jb','jae','je','jne','jbe','ja','js','jns','jp','jnp','jl','jge','jle','jg','jecxz','jcxz','loop','loope','loopne'}
def incode(a): return CB<=a<CE
def imm_target(i):
    """direct branch target (link address space)"""
    o=i.operands[0]
    if o.type==X86_OP_IMM: return o.imm&0xffffffff
    return None
def reloc_fields(i):
    for a in range(i.address+1,i.address+i.size-3):
        if a in relsites: yield a,relsites[a]
def table_of(i):
    o=i.operands[0]
    if o.type==X86_OP_MEM:
        for a,t in reloc_fields(i):
            if incode(t):
                l=[]; p=t
                while p in relsites and incode(relsites[p]): l.append(relsites[p]); p+=4
                return t,l
    return None,[]
entries={}   # addr -> 'call' | 'ref'
work=[]
def entry(a,k):
    if not incode(a): return
    if a not in entries:
        if dec(a) is None: return
        entries[a]=k; work.append(a)
    elif k=='call' : entries[a]='call'
seen=set(); tables=set()
def walk(a):
    st=[a]
    while st:
        a=st.pop()
        while a not in seen:
            i=dec(a)
            if i is None: break
            seen.add(a); m=i.mnemonic.replace('notrack ','').replace('bnd ','')
            nxt=a+i.size
            istbl=False
            if m=='call':
                t=imm_target(i)
                if t is not None:
                    entry(t,'call')
                    if t in NORETURN: break
                else:
                    tb,l=table_of(i)
                    for x in l: entry(x,'call')
            elif m=='jmp':
                t=imm_target(i)
                if t is not None:
                    if incode(t): st.append(t)
                else:
                    tb,l=table_of(i)
                    for x in l: st.append(x)
                    if tb: tables.add(tb)
                break
            elif m in JCC:
                t=imm_target(i)
                if incode(t): st.append(t)
            elif m in('ret','retf','iretd','hlt','iret','ljmp'):
                if m=='ljmp' : pass
                break
            elif m=='int' and i.operands[0].imm==0x21 : pass
            if m not in('call','jmp') :
                for o in i.operands:
                    if o.type==X86_OP_IMM:
                        v=(o.imm&0xffffffff)-DELTA
                        if incode(v) and any(t==v for _,t in reloc_fields(i)): entry(v,'ref')
            if m=='lcall':
                for at,k,ob,to in e.other:
                    if a<at<a+i.size and k==6: entry(e.objs[ob-1]['base']+to,'call')
            a=nxt
entry(e.entry,'call')
def drain():
    while work: walk(work.pop())
drain()
# data relocs to code
for at,t in sorted(e.relocs.items()):
    if at>=0x90000 and incode(t): entry(t,'ref')
drain()
# code-object relocs outside decoded instructions
covered=set()
for a in seen:
    covered.update(range(a,a+cache[a].size))
for at,t in sorted(e.relocs.items()):
    if at<0x80000 and at not in covered and incode(t): entry(t,'ref')
drain()
for l in hooks: entry(l,'call')
drain()
extra=os.path.join(os.path.dirname(os.path.abspath(HOOKF)),'extra_entries.txt')
if os.path.exists(extra):
    for l in open(extra):
        if l.strip(): entry(int(l.split()[0],16),'ref')
    drain()
print('entries',len(entries),'instrs',len(seen))
# patched code sites (self-modifying immediates)
patched=set()
for a in seen:
    i=cache[a]
    for o in i.operands[:1]:
        if o.type==X86_OP_MEM and o.mem.base==0 and o.mem.index==0:
            v=(o.mem.disp&0xffffffff)-DELTA
            if incode(v) and i.mnemonic in('mov','add'): patched.add(v)
pinst={}
for a in seen:
    i=cache[a]
    for p in patched:
        if a<p<a+i.size: pinst[a]=i
print('self-modified instrs',{hex(a):'%s %s'%(i.mnemonic,i.op_str) for a,i in pinst.items()})
# --- codegen --------------------------------------------------------------
R32={X86_REG_EAX:0,X86_REG_ECX:1,X86_REG_EDX:2,X86_REG_EBX:3,X86_REG_ESP:4,X86_REG_EBP:5,X86_REG_ESI:6,X86_REG_EDI:7}
R16={X86_REG_AX:0,X86_REG_CX:1,X86_REG_DX:2,X86_REG_BX:3,X86_REG_SP:4,X86_REG_BP:5,X86_REG_SI:6,X86_REG_DI:7}
R8L={X86_REG_AL:0,X86_REG_CL:1,X86_REG_DL:2,X86_REG_BL:3}; R8H={X86_REG_AH:0,X86_REG_CH:1,X86_REG_DH:2,X86_REG_BH:3}
SEG={X86_REG_ES:0,X86_REG_CS:1,X86_REG_SS:2,X86_REG_DS:3,X86_REG_FS:4,X86_REG_GS:5}
class Unsup(Exception): pass
def ea(o):
    m=o.mem; t=[]
    if m.base:
        if m.base in R32: t.append('R(%d)'%R32[m.base])
        elif m.base in R16: t.append('(R(%d)&0xffff)'%R16[m.base])
        else: raise Unsup('base')
    if m.index:
        if m.index in R32: t.append('R(%d)*%du'%(R32[m.index],m.scale))
        elif m.index in R16: t.append('(R(%d)&0xffff)'%R16[m.index])
        else: raise Unsup('idx')
    if (CUR[0],'disp') in patches: usedp.add((CUR[0],'disp')); t.append(patches[(CUR[0],'disp')])
    elif m.disp or not t: t.append('0x%xu'%(m.disp&0xffffffff))
    s='+'.join(t)
    if (m.base in R16) or (m.index in R16): s='((%s)&0xffff)'%s
    return s
def segof(o):
    m=o.mem
    if m.segment: 
        s=SEG[m.segment]
    else: s=2 if m.base in(X86_REG_EBP,X86_REG_ESP) else 3
    return s
def addr(o):
    s=segof(o); a=ea(o)
    if s in(1,2): return a
    return 'SB(%d)+%s'%(s,a)
class G:
    pass
def rd(i,k):
    o=i.operands[k]
    if o.type==X86_OP_REG:
        r=o.reg
        if r in R32: return 'R(%d)'%R32[r]
        if r in R16: return '(R(%d)&0xffff)'%R16[r]
        if r in R8L: return '(R(%d)&0xff)'%R8L[r]
        if r in R8H: return '((R(%d)>>8)&0xff)'%R8H[r]
        if r in SEG: return '(u32)c->sel[%d]'%SEG[r]
        raise Unsup('reg')
    if o.type==X86_OP_IMM:
        if (i.address,'imm') in patches: usedp.add((i.address,'imm')); return patches[(i.address,'imm')]
        if i.address in pinst and i.imm_offset and (i.address+i.imm_offset) in patched and i.imm_size==4:
            return 'r32(0x%xu)'%(i.address+i.imm_offset+DELTA)
        mask={1:0xff,2:0xffff,4:0xffffffff}[o.size if o.size in(1,2,4) else 4]
        return '0x%xu'%(o.imm&mask)
    if o.size not in(1,2,4): raise Unsup('size')
    return 'r%d(%s)'%(o.size*8,addr(o))
def wr(i,k,v):
    o=i.operands[k]
    if o.type==X86_OP_REG:
        r=o.reg
        if r in R32: return 'R(%d)=%s;'%(R32[r],v)
        if r in R16: return 'W16(%d,%s);'%(R16[r],v)
        if r in R8L: return 'WL(%d,%s);'%(R8L[r],v)
        if r in R8H: return 'WH(%d,%s);'%(R8H[r],v)
        if r in SEG: return 'load_seg(c,%d,%s);'%(SEG[r],v)
        raise Unsup('reg')
    if o.size not in(1,2,4): raise Unsup('size')
    return 'w%d(%s,%s);'%(o.size*8,addr(o),v)
CF,ZF,SF,OF,PF=1,2,4,8,16; ALL=31
ARITH={'add','sub','adc','sbb','cmp','neg'}
LOGIC={'and','or','xor','test'}
CCUSE={'o':OF,'no':OF,'b':CF,'ae':CF,'e':ZF,'ne':ZF,'be':CF|ZF,'a':CF|ZF,'s':SF,'ns':SF,'p':PF,'np':PF,'l':SF|OF,'ge':SF|OF,'le':SF|OF|ZF,'g':SF|OF|ZF}
CC={'o':'c->of','no':'!c->of','b':'c->cf','ae':'!c->cf','e':'c->zf','ne':'!c->zf','be':'(c->cf|c->zf)','a':'!(c->cf|c->zf)','s':'c->sf','ns':'!c->sf','p':'c->pf','np':'!c->pf','l':'(c->sf!=c->of)','ge':'(c->sf==c->of)','le':'(c->zf|(c->sf!=c->of))','g':'(!c->zf&&c->sf==c->of)'}
def base_m(i): return i.mnemonic.replace('notrack ','').replace('bnd ','').replace('lock ','')
def fl(i):
    """(use, def) flag sets; def only when always defined"""
    m=base_m(i)
    if m in('adc','sbb'): return CF,ALL
    if m in ARITH or m in LOGIC: return 0,ALL
    if m in('inc','dec'): return 0,ZF|SF|OF|PF
    if m in('clc','stc','cmc'): return (CF if m=='cmc' else 0),CF
    if m in('bt','bts','btr','btc'): return 0,CF
    if m in('mul','imul'): return 0,ALL
    if m in('shl','sal','shr','sar','shld','shrd'):
        o=i.operands[-1]
        if o.type==X86_OP_IMM and (o.imm&31): return 0,ALL
        return ALL,0
    if m in('rcl','rcr'): return CF|OF,0
    if m in('rol','ror'): return CF|OF,0
    if m.startswith('j') and m[1:] in CCUSE: return CCUSE[m[1:]],0
    if m.startswith('set') and m[3:] in CCUSE: return CCUSE[m[3:]],0
    if m in('loope','loopne'): return ZF,0
    if m in('pushfd','pushf','lahf'): return ALL,0
    if m in('popfd','popf','sahf'): return 0,0
    if m in('scasb','repne scasb','repe scasb','cmpsb','repe cmpsb','cmpsd','repe cmpsd','cmpsw','repe cmpsw','scasd','repne scasd','scasw','repne scasw'): return ALL,0
    if m in('call','ret','retf','iretd','int','jmp','lcall','ljmp'): return ALL,0
    if m in('lsl','lar','bsf','bsr','verr','verw'): return 0,ZF
    return 0,0
def szof(i,k=0): return i.operands[k].size
TY={1:'u8',2:'u16',4:'u32'}; STY={1:'s8',2:'s16',4:'s32'}
def setres(n,live,r='r'):
    s=''
    if live&ZF: s+='c->zf=!%s;'%r
    if live&SF: s+='c->sf=%s>>%d;'%(r,n*8-1)
    if live&PF: s+='c->pf=PAR(%s);'%r
    return s
def gen(i,live):
    m=base_m(i); n=szof(i) if i.operands else 4
    T=TY.get(n); S=STY.get(n); ops=i.operands
    if m in('nop','wait','fwait'): return ''
    if m=='mov':
        if ops[0].type==X86_OP_MEM and ops[1].type==X86_OP_REG and ops[1].reg in SEG: return 'w16(%s,%s);'%(addr(ops[0]),rd(i,1))
        if ops[0].type==X86_OP_REG and ops[0].reg in SEG and ops[1].type==X86_OP_MEM: return 'load_seg(c,%d,r16(%s));'%(SEG[ops[0].reg],addr(ops[1]))
        return wr(i,0,rd(i,1))
    if m=='movzx': return wr(i,0,rd(i,1))
    if m=='movsx': return wr(i,0,'(%s)(s32)(%s)%s'%('u32' if n==4 else 'u16',STY[szof(i,1)],rd(i,1)))
    if m=='lea': return wr(i,0,ea(ops[1]))
    if m in('add','adc','sub','sbb','cmp'):
        s='{%s a=%s,b=%s;'%(T,rd(i,0),rd(i,1))
        if m in('add','adc'):
            cin='+c->cf' if m=='adc' else ''
            s+='%s r=a+b%s;'%(T,cin); w=wr(i,0,'r') 
            if live&OF: s+='c->of=(%s)((a^r)&(b^r))>>%d;'%(T,n*8-1)
            cfs='c->cf=r<a;' if m=='add' else 'c->cf=((u64)a+b+c->cf)>>%d;'%(n*8)
            if live&CF: s+=cfs
        else:
            cin='-c->cf' if m=='sbb' else ''
            s+='%s r=a-b%s;'%(T,cin); w=wr(i,0,'r') if m!='cmp' else ''
            if live&OF: s+='c->of=(%s)((a^b)&(a^r))>>%d;'%(T,n*8-1)
            cfs='c->cf=a<b;' if m!='sbb' else 'c->cf=(u64)a<(u64)b+c->cf;'
            if live&CF: s+=cfs
        return s+setres(n,live)+w+'}'
    if m=='neg':
        s='{%s a=%s,r=-a;'%(T,rd(i,0))
        if live&CF: s+='c->cf=a!=0;'
        if live&OF: s+='c->of=(a&r)>>%d;'%(n*8-1)
        return s+setres(n,live)+wr(i,0,'r')+'}'
    if m in LOGIC:
        op={'and':'&','or':'|','xor':'^','test':'&'}[m]
        a,b=rd(i,0),rd(i,1)
        if m=='xor' and a==b: s='{%s r=0;'%T
        else: s='{%s r=%s%s%s;'%(T,a,op,b)
        if live&CF: s+='c->cf=0;'
        if live&OF: s+='c->of=0;'
        return s+setres(n,live)+(wr(i,0,'r') if m!='test' else '')+'}'
    if m in('inc','dec'):
        s='{%s r=%s%s1;'%(T,rd(i,0),'+' if m=='inc' else '-')
        if live&OF: s+='c->of=r==(%s)%s;'%(T,'(1u<<%d)'%(n*8-1) if m=='inc' else '((1u<<%d)-1)'%(n*8-1))
        return s+setres(n,live)+wr(i,0,'r')+'}'
    if m=='not': return wr(i,0,'(%s)~%s'%(T,rd(i,0)))
    if m in('shl','sal','shr','sar'):
        cnt=rd(i,1) if len(ops)>1 else '1u'
        imm=(len(ops)>1 and ops[1].type==X86_OP_IMM) or len(ops)==1
        s='{u32 n=(%s)&31;'%cnt
        if not imm: s+='if(n)'
        s+='{%s a=%s;'%(T,rd(i,0))
        if m in('shl','sal'):
            s+='%s r=n<%d?(u32)a<<n:0;'%(T,32 if n==4 else 32)
            if live&CF: s+='c->cf=n<=%d?((u32)a>>(%d-n))&1:0;'%(n*8,n*8)
            if live&OF: s+='c->of=(a^r)>>%d;'%(n*8-1)
        elif m=='shr':
            s+='%s r=(u32)a>>n;'%T
            if live&CF: s+='c->cf=((u32)a>>(n-1))&1;'
            if live&OF: s+='c->of=a>>%d;'%(n*8-1)
        else:
            s+='%s r=(s32)(%s)a>>n;'%(T,S)
            if live&CF: s+='c->cf=((s32)(%s)a>>(n-1))&1;'%S
            if live&OF: s+='c->of=0;'
        return s+setres(n,live)+wr(i,0,'r')+'}}'
    if m in('shld','shrd'):
        s='{u32 n=(%s)&31;if(n){%s a=%s,b=%s;'%(rd(i,2),T,rd(i,0),rd(i,1)); w=n*8
        if m=='shld': s+='%s r=(u32)a<<n|(u32)b>>(%d-n);'%(T,w)+('c->cf=((u32)a>>(%d-n))&1;'%w if live&CF else '')
        else: s+='%s r=(u32)a>>n|(u32)b<<(%d-n);'%(T,w)+('c->cf=((u32)a>>(n-1))&1;' if live&CF else '')
        if live&OF: s+='c->of=(a^r)>>%d;'%(w-1)
        return s+setres(n,live)+wr(i,0,'r')+'}}'
    if m in('rol','ror','rcl','rcr'):
        cnt=rd(i,1) if len(ops)>1 else '1u'
        return '{%s r=%s%d(c,%s,%s);%s}'%(T,m,n*8,rd(i,0),cnt,wr(i,0,'r'))
    if m=='imul':
        if len(ops)==1:
            if n==4: return '{s64 p=(s64)(s32)R(0)*(s32)%s;R(0)=p;R(2)=p>>32;c->cf=c->of=p!=(s32)p;}'%rd(i,0)
            if n==2: return '{s32 p=(s32)(s16)R(0)*(s16)%s;W16(0,p);W16(2,p>>16);c->cf=c->of=p!=(s16)p;}'%rd(i,0)
            return '{s32 p=(s32)(s8)R(0)*(s8)%s;W16(0,p);c->cf=c->of=p!=(s8)p;}'%rd(i,0)
        a,b=(0,1) if len(ops)==2 else (1,2)
        s='{s64 p=(s64)(%s)%s*(%s)%s;'%(S,rd(i,a),S,rd(i,b))
        if live&(CF|OF): s+='c->cf=c->of=p!=(%s)p;'%S
        return s+wr(i,0,'(%s)p'%T)+'}'
    if m=='mul':
        if n==4: return '{u64 p=(u64)R(0)*%s;R(0)=p;R(2)=p>>32;c->cf=c->of=R(2)!=0;}'%rd(i,0)
        if n==2: return '{u32 p=(R(0)&0xffff)*%s;W16(0,p);W16(2,p>>16);c->cf=c->of=(p>>16)!=0;}'%rd(i,0)
        return '{u32 p=(R(0)&0xff)*%s;W16(0,p);c->cf=c->of=(p>>8)!=0;}'%rd(i,0)
    if m in('div','idiv'): return '%s%d(c,%s,0x%x);'%(m,n*8,rd(i,0),i.address)
    if m=='cdq': return 'R(2)=(s32)R(0)>>31;'
    if m=='cwd': return 'W16(2,(s16)R(0)>>15);'
    if m=='cwde': return 'R(0)=(s32)(s16)R(0);'
    if m=='cbw': return 'W16(0,(s8)R(0));'
    if m=='xchg':
        if rd(i,0)==rd(i,1): return ''
        return '{%s a=%s,b=%s;%s%s}'%(T,rd(i,0),rd(i,1),wr(i,0,'b'),wr(i,1,'a')) if ops[0].type==X86_OP_REG and ops[1].type==X86_OP_REG else '{%s a=%s,b=%s;%s}'%(T,rd(i,0),rd(i,1),(wr(i,0,'b')+wr(i,1,'a')) if ops[0].type==X86_OP_MEM else wr(i,1,'a')+wr(i,0,'b'))
    if m=='push':
        if ops[0].size==2 and not(ops[0].type==X86_OP_REG and ops[0].reg in SEG): return '{u32 v=%s;R(4)-=2;w16(R(4),v);}'%rd(i,0)
        v=rd(i,0)
        if ops[0].type==X86_OP_IMM: v=rd(i,0)
        return '{u32 v=%s;R(4)-=4;w32(R(4),v);}'%v
    if m=='pop':
        if ops[0].size==2 and not(ops[0].type==X86_OP_REG and ops[0].reg in SEG): return '{u32 v=r16(R(4));R(4)+=2;%s}'%wr(i,0,'v')
        return '{u32 v=r32(R(4));R(4)+=4;%s}'%wr(i,0,'v')
    if m in('pushal','popal'): return m+'(c);'
    if m=='pushaw' or m=='popaw': raise Unsup(m)
    if m=='pushfd': return 'push32(c,get_flags(c));'
    if m=='popfd': return 'set_flags(c,pop32(c));'
    if m=='pushf': return '{R(4)-=2;w16(R(4),get_flags(c));}'
    if m=='popf': return '{u32 v=r16(R(4));R(4)+=2;set_flags(c,v);}'
    if m=='lahf': return 'WH(0,get_flags(c));'
    if m=='sahf': return 'set_flags(c,(get_flags(c)&~0xffu)|((R(0)>>8)&0xff));'
    if m=='enter': return '{push32(c,R(5));R(5)=R(4);R(4)-=%du;}'%(ops[0].imm&0xffff) 
    if m=='leave': return '{R(4)=R(5);R(5)=pop32(c);}'
    if m=='clc': return 'c->cf=0;'
    if m=='stc': return 'c->cf=1;'
    if m=='cmc': return 'c->cf^=1;'
    if m=='cld': return 'c->df=0;'
    if m=='std': return 'c->df=1;'
    if m=='cli': return 'c->iflag=0;'
    if m=='sti': return 'c->iflag=1;'
    if m in('bt','bts','btr','btc'):
        op={'bt':'','bts':'|','btr':'&~','btc':'^'}[m]
        if ops[0].type==X86_OP_MEM and ops[1].type!=X86_OP_IMM and n==4:
            s='{u32 b=%s,ad=%s+((s32)b>>5)*4;u32 a=r32(ad);'%(rd(i,1),addr(ops[0]))
            s+='c->cf=(a>>(b&31))&1;'
            if op: s+='w32(ad,a%s(1u<<(b&31)));'%op
            return s+'}'
        s='{%s a=%s;u32 b=%s&%d;c->cf=(a>>b)&1;'%(T,rd(i,0),rd(i,1),n*8-1)
        if op: s+=wr(i,0,'a%s(1u<<b)'%op)
        return s+'}'
    if m in('bsf','bsr'): return '{u32 v=%s;c->zf=!v;if(v){%s}}'%(rd(i,1),wr(i,0,'(u32)__builtin_ctz(v)' if m=='bsf' else '(u32)(31-__builtin_clz(v))'))
    if m.startswith('set') and m[3:] in CC: return wr(i,0,CC[m[3:]])
    if m in('lds','les','lfs','lgs','lss'):
        sg={'lds':3,'les':0,'lfs':4,'lgs':5,'lss':2}[m]; a=addr(ops[1])
        return '{u32 ad=%s,v=r32(ad);load_seg(c,%d,r16(ad+4));%s}'%(a,sg,wr(i,0,'v'))
    mm=re.match(r'^(rep |repe |repne )?(movs|stos|lods|scas|cmps)([bwd])$',m)
    if mm:
        rp=(mm.group(1) or '').strip(); w={'b':8,'w':16,'d':32}[mm.group(3)]; op=mm.group(2)
        if op in('movs','stos','lods') and any(b in(0xf2,0xf3) for b in mem[i.address:i.address+i.size-1]): rp='rep'
        sg=3
        for o in ops:
            if o.type==X86_OP_MEM and o.mem.segment and o.mem.base==X86_REG_ESI: sg=SEG[o.mem.segment]
        return '%s%d%s(c,SB(%d));'%(op,w,('_'+rp) if rp else '',sg)
    if m=='rep outsb': return 'while(R(1)){port_out(c,R(2)&0xffff,r8(SB(3)+R(6)),1);R(6)+=STEP(1);R(1)--;}'
    if m=='rep insb': return 'while(R(1)){w8(SB(0)+R(7),port_in(c,R(2)&0xffff,1));R(7)+=STEP(1);R(1)--;}'
    if m in('insb','outsb','insd','outsd'): raise Unsup(m)
    if m=='in':
        return '{u32 v=port_in(c,%s,%d);%s}'%(rd(i,1),n,wr(i,0,'v'))
    if m=='out': 
        return 'port_out(c,%s,%s,%d);'%(rd(i,0),rd(i,1),szof(i,1))
    if m=='xlatb': return 'WL(0,r8(SB(3)+R(3)+(R(0)&0xff)));'
    if m=='int': return 'c->eip=0x%x;do_int(c,0x%x);'%(i.address+i.size+DELTA,ops[0].imm&0xff)
    if m=='cpuid': return 'do_cpuid(c);'
    if m=='aam': return '{u32 a=R(0)&0xff;W16(0,((a/10)<<8)|(a%10));}'
    if m in('lsl',): return '{c->zf=1;%s}'%wr(i,0,'sel_limit(%s)'%rd(i,1))
    if m in('lar',): return '{c->zf=1;%s}'%wr(i,0,'0xf300')
    if m in('verr','verw'): return 'c->zf=1;'
    if m in('sldt','smsw','str','sgdt','sidt'): return 'trap(c,0x%x,"%s");'%(i.address,m)
    # x87
    if m.startswith('f'):
        f=fpu(i,m)
        if f is not None: return f
    raise Unsup(m)
def fpu(i,m):
    ops=i.operands
    def mem_():
        o=ops[0]; a=addr(o)
        return {4:'(double)rf32(%s)',8:'rf64(%s)',10:'rf80(%s)'}[o.size]%a
    def sti(o): return o.reg-X86_REG_ST0
    ism=bool(ops) and ops[0].type==X86_OP_MEM
    if m in('fninit','finit'): return 'c->ftop=0;c->fcw=0x37f;'
    if m in('fnclex','fclex'): return ''
    if m=='fldz': return 'fpush(c,0.0);'
    if m=='fld1': return 'fpush(c,1.0);'
    if m=='fld': return 'fpush(c,%s);'%(mem_() if ism else 'ST(%d)'%sti(ops[0]))
    if m=='fild': return 'fpush(c,%s);'%({2:'(double)(s16)r16(%s)',4:'(double)(s32)r32(%s)',8:'(double)(s64)r64(%s)'}[ops[0].size]%addr(ops[0]))
    if m in('fst','fstp'):
        p='fpop(c);' if m=='fstp' else ''
        if ism: return {4:'wf32(%s,(float)ST(0));',8:'wf64(%s,ST(0));',10:'wf80(%s,ST(0));'}[ops[0].size]%addr(ops[0])+p
        return 'ST(%d)=ST(0);'%sti(ops[0])+p
    if m in('fist','fistp'):
        p='fpop(c);' if m=='fistp' else ''
        return {2:'w16(%s,(u32)frnd(c,ST(0)));',4:'w32(%s,(u32)frnd(c,ST(0)));',8:'w64(%s,frnd(c,ST(0)));'}[ops[0].size]%addr(ops[0])+p
    mm=re.match(r'^f(i?)(add|sub|subr|mul|div|divr)(p?)$',m)
    if mm:
        e_={'add':'%s+%s','mul':'%s*%s','sub':'%s-%s','div':'%s/%s','subr':'%s-%s','divr':'%s/%s'}[mm.group(2)]; rev=mm.group(2) in('subr','divr')
        if ism:
            b=mem_() if not mm.group(1) else {2:'(double)(s16)r16(%s)',4:'(double)(s32)r32(%s)'}[ops[0].size]%addr(ops[0]); d='ST(0)'
            x=(b,d) if rev else (d,b); return '%s=%s;'%(d,e_%x)
        if mm.group(3):
            k=sti(ops[0]) if ops else 1; d='ST(%d)'%k; b='ST(0)'
            x=(b,d) if rev else (d,b); return '%s=%s;fpop(c);'%(d,e_%x)
        rs=[o for o in ops if o.type==X86_OP_REG]
        if len(rs)==2: d,b='ST(%d)'%sti(rs[0]),'ST(%d)'%sti(rs[1])
        else: d,b='ST(0)','ST(%d)'%sti(rs[0])
        x=(b,d) if rev else (d,b); return '%s=%s;'%(d,e_%x)
    if m in('fcom','fcomp','fcompp','fucom','fucomp','fucompp','ftst'):
        b='0.0' if m=='ftst' else (mem_() if ism else 'ST(%d)'%(sti(ops[0]) if ops else 1))
        return 'fcmp_(c,ST(0),%s);'%b+{'fcomp':'fpop(c);','fucomp':'fpop(c);','fcompp':'fpop(c);fpop(c);','fucompp':'fpop(c);fpop(c);'}.get(m,'')
    if m in('fnstsw','fstsw'): return wr(i,0,'fsw(c)')
    if m in('fnstcw','fstcw'): return 'w16(%s,c->fcw);'%addr(ops[0])
    if m=='fldcw': return 'c->fcw=r16(%s);'%addr(ops[0])
    if m=='fchs': return 'ST(0)=-ST(0);'
    if m=='fabs': return 'ST(0)=fabs(ST(0));'
    if m=='fsqrt': return 'ST(0)=sqrt(ST(0));'
    if m=='frndint': return 'ST(0)=(double)frnd(c,ST(0));'
    if m=='fxch': return '{double t=ST(0);ST(0)=ST(%d);ST(%d)=t;}'%((sti(ops[0]),)*2 if ops else (1,1))
    return None
def collect(root):
    """instrs of function at root (jumps followed; other call-entries become tail calls)"""
    body=set(); st=[root]
    while st:
        a=st.pop()
        while a not in body:
            if a!=root and (entries.get(a)=='call' or a in hooks): break
            i=dec(a)
            if i is None: break
            body.add(a); m=base_m(i); nxt=a+i.size
            if m in JCC:
                t=imm_target(i)
                if incode(t): st.append(t)
            elif m=='jmp':
                t=imm_target(i)
                if t is not None:
                    if incode(t): st.append(t)
                else: st+=table_of(i)[1]
                break
            elif m in('ret','retf','iretd','hlt','ljmp'): break
            elif m=='call' and imm_target(i) in NORETURN: break
            a=nxt
    return body
def flow(root,body):
    """flag liveness"""
    order=sorted(body,reverse=True); livein={}
    changed=True; succ={}
    for a in order:
        i=cache[a]; m=base_m(i); nx=a+i.size; s=[]
        if m in JCC: s=[nx,imm_target(i)]
        elif m=='jmp':
            t=imm_target(i); s=[t] if t is not None else table_of(i)[1]+[None]
        elif m in('ret','retf','iretd','hlt','ljmp'): s=[None]
        else: s=[nx]
        succ[a]=s
    out={}
    while changed:
        changed=False
        for a in order:
            o=0
            for s in succ[a]: o|=livein.get(s,0) if s in body else ALL
            u,d=fl(cache[a]); li=u|(o&~d)
            out[a]=o
            if livein.get(a)!=li: livein[a]=li; changed=True
    return out,succ
def fn(a): return hooks[a] if a in hooks else 'f_%x'%a
SAFE='if(UNLIKELY(irq_pending)&&c->iflag)service_irq(c);'
unsup={}
def emit(root):
    body=collect(root); live,succ=flow(root,body); o=[]
    order=sorted(body); labels=set()
    for a in order:
        for s in succ[a]:
            if s in body and s!=a+cache[a].size or (base_m(cache[a])in JCC or base_m(cache[a])=='jmp') and s in body: labels.add(s)
    def go(t,frm):
        sp=SAFE if t is not None and t<=frm else ''
        if t in body: return '%sgoto L_%x;'%(sp,t)
        if t in entries or t in hooks: return '%sTAIL(%s);'%(sp,fn(t))
        return 'c->eip=0x%x;TAIL(dispatch);'%(t+DELTA)
    o.append('void f_%x(CPU*c){'%root)
    if order and order[0]!=root: o.append('goto L_%x;'%root); labels.add(root)
    for idx,a in enumerate(order):
        i=cache[a]; m=base_m(i); nx=a+i.size; CUR[0]=a
        pre='L_%x:;'%a if a in labels else ''
        try:
            if m=='call':
                t=imm_target(i)
                if t is not None:
                    if t in entries or t in hooks: s='CALL(0x%xu,%s);'%(nx+DELTA,fn(t))
                    else: s='trap(c,0x%x,"bad call");'%a
                elif i.operands[0].type==X86_OP_MEM and i.operands[0].size==6 :
                    s='{u32 ad=%s;CALLFI(0x%xu,r32(ad));}'%(addr(i.operands[0]),nx+DELTA)
                else: s='{u32 t=%s;CALLI(0x%xu,t);}'%(rd(i,0),nx+DELTA)
            elif m=='lcall':
                b=bytes(mem[a:a+7])
                if b[0]==0x9a: s='CALLFI(0x%xu,0x%xu);'%(nx+DELTA,struct.unpack_from('<I',b,1)[0])
                else: s='{u32 ad=%s;CALLFI(0x%xu,r32(ad));}'%(addr(i.operands[0]),nx+DELTA)
            elif m in('jmp','ljmp'):
                t=imm_target(i) if m=='jmp' else None
                if t is not None: s=go(t,a) if incode(t) else 'trap(c,0x%x,"bad jmp");'%a
                elif m=='ljmp' and i.operands[0].type!=X86_OP_MEM: s='c->eip=%s;TAIL(dispatch);'%rd(i,1)
                else:
                    tb,l=table_of(i)
                    if i.operands[0].type==X86_OP_MEM and (m=='ljmp' or i.operands[0].size!=4): v='r32(%s)'%addr(i.operands[0])
                    else: v=rd(i,0)
                    s='{u32 t=%s;'%v
                    if tb:
                        s+='switch(t){'+''.join('case 0x%xu:%s'%(x+DELTA,go(x,a) if x in body or x in entries else 'break;') for x in sorted(set(l)))+'}'
                    s+='c->eip=t;TAIL(dispatch);}'
            elif m in JCC:
                t=imm_target(i)
                if m=='loop': cond='(--R(1))'
                elif m=='loope': cond='(--R(1))&&c->zf'
                elif m=='loopne': cond='(--R(1))&&!c->zf'
                elif m=='jecxz': cond='!R(1)'
                elif m=='jcxz': cond='!(R(1)&0xffff)'
                else: cond=CC[m[1:]]
                s='if(%s){%s}'%(cond,go(t,a) if incode(t) else 'trap(c,0x%x,"bad jcc");'%a)
            elif m=='ret':
                s='c->eip=pop32(c);TAIL(dispatch);' if a in(0x7ac96,0x7ad17) else 'RET(%d);'%(i.operands[0].imm if i.operands else 0)
            elif m=='retf': s='RETF(%d);'%(i.operands[0].imm if i.operands else 0)
            elif m=='iretd': s='{u32 t=pop32(c);pop32(c);set_flags(c,pop32(c));c->eip=t;return;}'
            else: s=gen(i,live[a])
        except (Unsup,KeyError) as ex:
            s='trap(c,0x%x,"%s");'%(a,(i.mnemonic+' '+i.op_str).replace('"','')); unsup[a]=i.mnemonic
        o.append('%s%s /* %x %s %s */'%(pre,s,a,i.mnemonic,i.op_str.replace('*/','')))
        # fallthrough not adjacent
        if m not in('jmp','ret','retf','iretd','ljmp','hlt'):
            nxt_in=order[idx+1] if idx+1<len(order) else None
            if m=='call' and imm_target(i) in NORETURN: o.append('trap(c,0x%x,"noreturn returned");return;'%a)
            elif nxt_in!=nx:
                if nx in body: labels.add(nx); o.append('goto L_%x;'%nx)
                elif nx in entries or nx in hooks: o.append('TAIL(%s);'%fn(nx))
                else: o.append('trap(c,0x%x,"fell off");return;'%nx)
        elif m=='hlt': o.append('trap(c,0x%x,"hlt");return;'%a)
    # fix labels inserted late
    o2=[]
    for idx,l in enumerate(o): o2.append(l)
    txt='\n'.join(o2)+'}\n'
    for m_ in set(re.findall(r'goto L_([0-9a-f]+);',txt)):
        if 'L_%s:;'%m_ not in txt:
            txt=re.sub(r'(?m)^(.*/\* %s )'%m_,lambda q:'L_%s:;'%m_+q.group(1),txt,count=1)
    return txt
os.makedirs(OUT,exist_ok=True)
for f in os.listdir(OUT):
    if f.startswith('gen_'): os.remove(os.path.join(OUT,f))
roots=[a for a in sorted(entries) if a not in hooks or True]
with open(OUT+'/gen_decl.h','w') as h:
    for a in roots: h.write('void f_%x(CPU*c);\n'%a)
    for n in sorted(set(hooks.values())): h.write('void %s(CPU*c);\n'%n)
N=24; chunk=[[] for _ in range(N)]; sizes=[0]*N
per=0
texts=[(a,emit(a)) for a in roots]
tot=sum(len(t) for _,t in texts); k=0;acc=0
for a,t in texts:
    chunk[min(N-1,int(acc*N/tot))].append(t); acc+=len(t)
for k in range(N):
    open(OUT+'/gen_%02d.c'%k,'w').write('#include "../src/cpu.h"\n#include "gen_decl.h"\n'+''.join(chunk[k]))
with open(OUT+'/gen_table.c','w') as f:
    f.write('#include "../src/cpu.h"\n#include "gen_decl.h"\nconst FnEnt fn_table[]={\n')
    for a in roots: f.write('{0x%xu,%s},\n'%(a+DELTA,fn(a)))
    f.write('};\nconst int fn_count=%d;\nconst u32 guest_entry=0x%xu,guest_stack=0x%xu;\n'%(len(roots),e.entry+DELTA,e.stack+DELTA))
# image blob: from 0x10000
with open(OUT+'/image.bin','wb') as f: f.write(bytes(mem[0x10000:e.objs[2]['base']+e.objs[2]['size']]))
print('unsupported',len(unsup),sorted(set(unsup.values())), 'C bytes',tot)

for p in patches:
    if p not in usedp: print('UNUSED PATCH %x %s'%p,file=sys.stderr)
