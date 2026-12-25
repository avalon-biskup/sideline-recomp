import sys; from le import LE; from capstone import *; from collections import Counter
e=LE(sys.argv[1]); md=Cs(CS_ARCH_X86,CS_MODE_32); md.detail=True; md.skipdata=True
for o in e.objs:
    if not o['flags']&4: continue
    c=Counter(); ints={}; ports=Counter()
    for i in md.disasm(bytes(e.mem[o['base']:o['base']+o['size']]),o['base']):
        c[i.mnemonic]+=1
        if i.mnemonic=='int': ints.setdefault(i.op_str,[]).append(hex(i.address))
        if i.mnemonic in('in','out','insb','outsb','cli','sti','iretd','lgs','lfs','les','lds','lss'): ports[i.mnemonic+' '+i.op_str]+=1
    print(hex(o['base']),sum(c.values()),len(c)); print(c.most_common()); print({k:(len(v),v[:12]) for k,v in ints.items()}); print(ports)
