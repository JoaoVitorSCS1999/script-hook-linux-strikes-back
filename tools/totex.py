import struct,sys,io
from PIL import Image
def atlas(path,fmt):
    d=open(path,'rb').read()[-5592432:][:4194304]
    hdr=struct.pack('<4sIIIIIII44x',b'DDS ',124,0x1007,2048,2048,4194304,0,1)+struct.pack('<II4s20x',32,4,fmt)+struct.pack('<I16x',0x1000)
    if fmt==b'DX10': hdr+=struct.pack('<IIIII',98,3,0,1,0)  # BC7_UNORM
    return Image.open(io.BytesIO(hdr+d)).convert('RGBA')
