import struct,sys,collections
d=open(sys.argv[1],'rb').read()
u32=lambda o:struct.unpack_from('<I',d,o)[0]; u64=lambda o:struct.unpack_from('<Q',d,o)[0]
st={}
for i in range(u32(8)):
    t,sz,rva=struct.unpack_from('<III',d,u32(12)+12*i); st[t]=(sz,rva)
mods=[]
r=st[4][1]
for i in range(u32(r)):
    o=r+4+108*i; base=u64(o); size=u32(o+8); n=u32(o+20)
    name=d[n+4:n+4+u32(n)].decode('utf-16le'); mods.append((base,size,name.split('\\')[-1]))
def who(a):
    for b,s,n in mods:
        if b<=a<b+s: return f'{n}+0x{a-b:x}'
print('loaded of interest:',[n for _,_,n in mods if any(k in n.lower() for k in ('scripthook','dinput8','jetpack','customizer','mangohud','winewayland','d3d11','dxgi'))])
if 6 in st:
    r=st[6][1]; tid=u32(r); code=u32(r+8); addr=u64(r+24); n=u32(r+32)
    print('exception',hex(code),'at',hex(addr),who(addr),'params',[hex(u64(r+40+8*i)) for i in range(n)],'thread',tid)
    ctx=u32(r+164)
    regs='rax rcx rdx rbx rsp rbp rsi rdi r8 r9 r10 r11 r12 r13 r14 r15 rip'.split()
    R={k:u64(ctx+0x78+8*i) for i,k in enumerate(regs)}
    print({k:hex(v) for k,v in R.items()}, who(R['rip']))
    r=st[3][1]
    for i in range(u32(r)):
        o=r+4+48*i
        if u32(o)==tid:
            start=u64(o+24); sz=u32(o+32); rva=u32(o+36); out=[]
            for a in range(R['rsp'],start+sz-7,8):
                w=who(u64(rva+a-start))
                if w: out.append(w)
            print('stack scan:',out[:45])
else: print('no exception stream',sorted(st))
