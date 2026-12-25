"""LE (Linear Executable) loader: maps the objects, applies fixups."""
import struct
class LE:
    def __init__(s,path):
        d=open(path,'rb').read(); lfa=struct.unpack_from('<I',d,0x3c)[0]
        h=d[lfa:]; u=lambda o:struct.unpack_from('<I',h,o)[0]
        assert h[:2]==b'LE'
        s.npages=u(0x14); s.eip_obj,s.eip=u(0x18),u(0x1c); s.esp_obj,s.esp=u(0x20),u(0x24)
        s.pgsz=u(0x28); s.lastpg=u(0x2c); objt,nobj=u(0x40),u(0x44); pmap=u(0x48)
        fpt,frt=u(0x68),u(0x6c); datap=u(0x80)
        s.objs=[]
        for i in range(nobj):
            vs,base,fl,pi,pc,_=struct.unpack_from('<6I',h,objt+24*i); s.objs.append(dict(size=vs,base=base,flags=fl,pi=pi,pc=pc))
        top=max(o['base']+o['size'] for o in s.objs); s.mem=bytearray(top+0x1000)
        s.relocs={}   # linear addr of a 32-bit absolute -> target linear
        s.rel32={}; s.other=[]
        for oi,o in enumerate(s.objs):
            for p in range(o['pc']):
                pn=o['pi']-1+p; e=struct.unpack_from('>I',h,pmap+4*pn)[0]>>8
                if e==0: continue
                off=datap+(e-1)*s.pgsz; n=s.lastpg if e==s.npages else s.pgsz
                s.mem[o['base']+p*s.pgsz:o['base']+p*s.pgsz+n]=d[off:off+n]
        for oi,o in enumerate(s.objs):
            for p in range(o['pc']):
                pn=o['pi']-1+p; a,b=struct.unpack_from('<2I',h,fpt+4*pn); q=frt+a; end=frt+b; base=o['base']+p*s.pgsz
                while q<end:
                    src,fl=h[q],h[q+1]; q+=2; cnt=None
                    if src&0x20: cnt=h[q]; q+=1; so=None
                    else: so=struct.unpack_from('<h',h,q)[0]; q+=2
                    if (fl&3)!=0: raise Exception('non-internal fixup %x %x'%(src,fl))
                    if fl&0x40: ob=struct.unpack_from('<H',h,q)[0]; q+=2
                    else: ob=h[q]; q+=1
                    to=0
                    if (src&15)!=2:
                        if fl&0x10: to=struct.unpack_from('<I',h,q)[0]; q+=4
                        else: to=struct.unpack_from('<H',h,q)[0]; q+=2
                    l=[so]
                    if cnt is not None: l=list(struct.unpack_from('<%dh'%cnt,h,q)); q+=2*cnt
                    for x in l:
                        at=base+x; t=s.objs[ob-1]['base']+to; k=src&15
                        if k==7: struct.pack_into('<I',s.mem,at,t); s.relocs[at]=t
                        elif k==8: struct.pack_into('<I',s.mem,at,(t-at-4)&0xffffffff); s.rel32[at]=t
                        else: s.other.append((at,k,ob,to))
        s.entry=s.objs[s.eip_obj-1]['base']+s.eip; s.stack=s.objs[s.esp_obj-1]['base']+s.esp
if __name__=='__main__':
    import sys
    e=LE(sys.argv[1])
    for o in e.objs: print({k:hex(v) for k,v in o.items()})
    print('entry',hex(e.entry),'stack',hex(e.stack),'relocs',len(e.relocs),'rel32',len(e.rel32),'other',[(hex(a),k,o,hex(t)) for a,k,o,t in e.other[:40]],len(e.other))
