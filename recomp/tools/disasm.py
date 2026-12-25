import sys; from le import LE; from capstone import *
e=LE(sys.argv[1]); md=Cs(CS_ARCH_X86,CS_MODE_32); md.skipdata=True
out=open(sys.argv[2],'w')
for o in e.objs[:2]:
    for i in md.disasm(bytes(e.mem[o['base']:o['base']+o['size']]),o['base']):
        c=''
        for a in range(i.address+1,i.address+i.size):
            if a in e.relocs:
                t=e.relocs[a]
                if t>=0x90000:
                    s=bytes(e.mem[t:t+48]).split(b'\0')[0]
                    c+=' ; "%s"'%s.decode('latin1') if len(s)>3 and all(32<=x<127 for x in s) else ''
        out.write('%05x: %-8s %s%s\n'%(i.address,i.mnemonic,i.op_str,c))
