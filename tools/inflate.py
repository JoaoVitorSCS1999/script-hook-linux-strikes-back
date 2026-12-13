"""Raw deflate with the block type numbers remapped (the game's DFLT blocks)."""
LB=[3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258]
LE=[0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0]
DB=[1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577]
DE=[0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13]
def huff(lengths):
    count=[0]*16
    for l in lengths: count[l]+=1
    count[0]=0; code=0; nxt=[0]*16
    for i in range(1,16): code=(code+count[i-1])<<1; nxt[i]=code
    return {(l,nxt[l]+sum(1 for x in lengths[:s] if x==l)):s for s,l in enumerate(lengths) if l}
def inflate(data,size,types={0:'dyn',1:'fixed',2:'stored'}):
    pos=0
    def bits(n):
        nonlocal pos
        v=0
        for i in range(n):
            v|=((data[pos>>3]>>(pos&7))&1)<<i; pos+=1
        return v
    def sym(t):
        c=0
        for l in range(1,16):
            c=(c<<1)|bits(1)
            if (l,c) in t: return t[(l,c)]
        raise ValueError('bad code')
    out=bytearray()
    while len(out)<size:
        final=bits(1); kind=types[bits(2)]
        if kind=='stored':
            pos=(pos+7)&~7; n=bits(16); bits(16); out+=data[pos>>3:(pos>>3)+n]; pos+=8*n
        else:
            if kind=='fixed':
                lt=huff([8]*144+[9]*112+[7]*24+[8]*8); dt=huff([5]*30)
            else:
                hl=bits(5)+257; hd=bits(5)+1; hc=bits(4)+4
                cl=[0]*19
                for i in [16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15][:hc]: cl[i]=bits(3)
                ct=huff(cl); L=[]
                while len(L)<hl+hd:
                    s=sym(ct)
                    if s<16: L.append(s)
                    elif s==16: L+=[L[-1]]*(3+bits(2))
                    elif s==17: L+=[0]*(3+bits(3))
                    else: L+=[0]*(11+bits(7))
                lt=huff(L[:hl]); dt=huff(L[hl:])
            while True:
                s=sym(lt)
                if s<256: out.append(s)
                elif s==256: break
                else:
                    n=LB[s-257]+bits(LE[s-257]); d=sym(dt); dist=DB[d]+bits(DE[d])
                    for _ in range(n): out.append(out[-dist])
        if final: break
    return bytes(out)
