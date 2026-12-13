"""Read-only reader for the game's CC40TAD archives: names, records, DFLT blocks."""
import sys,struct
from inflate import inflate
class Dat:
    def __init__(self,path):
        self.f=open(path,'rb'); a,sz=struct.unpack('<II',self.f.read(8))
        off=((a^0xffffffff)<<8)+0x100 if a&0x80000000 else a
        self.f.seek(off); self.t=t=self.f.read(sz); self.off=off
        self.ver,self.two,self.files,self.nnodes,self.nsize=struct.unpack_from('>iIIII',t,0xc)
        self.base=0x20
    def name(self,o):
        if o==0xffffffff or self.base+o>=len(self.t): return ''
        return self.t[self.base+o:self.t.index(b'\0',self.base+o)].decode('latin1')
    def nodes(self):
        p=self.base+self.nsize
        return [struct.unpack_from('>HHIHH',self.t,p+12*i) for i in range(self.nnodes)], p+12*self.nnodes

def records(d):
    N,q=d.nodes()
    q+=4
    ver,count=struct.unpack_from('>iI',d.t,q); q+=8
    return [struct.unpack_from('>IIII',d.t,q+16*i) for i in range(count)]   # type, offset, zsize, size

def paths(d):
    N,_=d.nodes(); out={}
    inner={P for A,B,n,P,X in N[1:]}
    for i,(A,B,n,P,X) in enumerate(N):
        if i==0 or i in inner: continue
        parts=[]; j=i
        while j: parts.append(d.name(N[j][2])); j=N[j][3]
        out['/'.join(reversed(parts))]=X
    return out

def read(d,rec):
    typ,off,zsize,size=rec
    d.f.seek(off); raw=d.f.read(zsize)
    if raw[:4]!=b'DFLT': return raw
    out=bytearray(); p=0
    while p<len(raw) and raw[p:p+4]==b'DFLT':
        z,u=struct.unpack_from('<II',raw,p+4); c=raw[p+12:p+12+z]
        out+=c if z==u else inflate(c,u); p+=12+z
    return bytes(out)
