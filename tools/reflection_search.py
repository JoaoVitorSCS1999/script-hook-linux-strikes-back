"""Read the game's reflection records (class name, field names and offsets) from the running game. Read-only."""
import os,re,struct,sys,mmap
exe=os.path.expanduser('~/Games/Steam/steamapps/common/LEGO Star Wars - The Skywalker Saga/LEGOSTARWARSSKYWALKERSAGA_DX11.exe')
pid=None
for p in filter(str.isdigit,os.listdir('/proc')):
    try: maps=open(f'/proc/{p}/maps').read()
    except OSError: continue
    if 'ScriptHookLSWSS.dll' in maps: pid=int(p)
if not pid: sys.exit('game not running')
mem=open(f'/proc/{pid}/mem','rb',0)
def rd(a,n):
    try: mem.seek(a); return mem.read(n)
    except (OSError,ValueError,OverflowError): return b''
def q(a): b=rd(a,8); return int.from_bytes(b,'little') if len(b)==8 else 0
def cstr(a): return rd(a,96).split(b'\0')[0].decode('latin1') if a>0x10000 else ''
ef=open(exe,'rb'); m=mmap.mmap(ef.fileno(),0,access=mmap.ACCESS_READ)
pe=struct.unpack_from('<I',m,0x3c)[0]; ns=struct.unpack_from('<H',m,pe+6)[0]; o=struct.unpack_from('<H',m,pe+20)[0]
secs=[struct.unpack_from('<IIII',m,pe+24+o+40*i+8) for i in range(ns)]
def rva(off):
    for vs,va,rs,ro in secs:
        if ro<=off<ro+rs: return va+off-ro
want=sys.argv[1].lower(); seen=set()
for x in re.finditer(rb'\xE8.{4}\x48\x89\x05.{4}\xC7\x40\x6C',m,re.S):
    r=rva(x.start())
    if r is None: continue
    disp=struct.unpack_from('<i',m,x.start()+8)[0]
    rec=q(0x140000000+r+12+disp)
    if not rec or rec in seen: continue
    seen.add(rec); name=cstr(q(rec+0x48))
    arr=q(rec+0x110); k=0
    while arr and k<400:
        fn=q(arr+8*k)
        if not fn: break
        fname=cstr(q(fn+0x40))
        if not fname: break
        if re.search(want,fname,re.I): print('func',name,'.',fname,hex(q(fn+0x70)))
        k+=1
    f=q(rec+0xb0); n=0
    while f and n<300:
        if re.search(want,cstr(q(f+0x50)),re.I): print('field',name,'.',cstr(q(f+0x50)),':',cstr(q(f+0x78)),struct.unpack('<i',rd(f+0x70,4) or b'\xff'*4)[0])
        f=q(f+0x40); n+=1
    if re.search(want,name,re.I): print('class',name,hex(rec))
print('records',len(seen))
