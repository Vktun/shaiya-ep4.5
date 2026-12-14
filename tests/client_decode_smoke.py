import pathlib
import struct
import subprocess
import sys
import tempfile

exe = pathlib.Path(sys.argv[1]).resolve(strict=True)
def u32(n): return struct.pack("<I", n)
def name(s):
    b=s.encode("ascii")+b"\0"
    return u32(len(b))+b
def dds(w,h,fmt,payload,mips=1):
    a=bytearray(128);a[:4]=b"DDS "
    def put(p,v): struct.pack_into("<I",a,p,v)
    put(4,124);put(8,0x1007|(0x20000 if mips>1 else 0));put(12,h);put(16,w);put(28,mips)
    put(76,32);put(108,0x1000)
    if fmt in (b"DXT1",b"DXT3",b"DXT5"):
        put(80,4);a[84:88]=fmt
    else:
        put(80,0x41);put(88,32);put(92,0xff0000);put(96,0xff00);put(100,0xff);put(104,0xff000000)
    return bytes(a)+payload

with tempfile.TemporaryDirectory() as directory:
    root=pathlib.Path(directory);sah=root/"data.sah";saf=root/"data.saf"
    def call(command,blob,code=0):
        saf.write_bytes(blob)
        record=name("asset")+struct.pack("<QII",0,len(blob),0)
        sah.write_bytes(b"SAH"+u32(0)+u32(1)+b"\0"*40+name("")+u32(1)+record+u32(0)+b"\0"*8)
        r=subprocess.run([str(exe),str(sah),str(saf),command,"asset"],capture_output=True,timeout=5)
        assert r.returncode==code,(command,r.returncode,r.stderr)
        return r.stdout
    red=struct.pack("<HHI",0xf800,0,0)
    assert call("dds-rgba",dds(3,2,b"DXT1",red))==bytes([255,0,0,255])*6
    transparent=struct.pack("<HHI",0,0xffff,0xffffffff)
    assert call("dds-rgba",dds(4,4,b"DXT1",transparent))==b"\0"*64
    assert call("dds-rgba",dds(4,4,b"DXT3",b"\x88"*8+red))==bytes([255,0,0,136])*16
    assert call("dds-rgba",dds(4,4,b"DXT5",bytes([200,10])+b"\0"*6+red))==bytes([255,0,0,200])*16
    assert call("dds-rgba",dds(1,1,b"BGRA",bytes([1,2,3,4])))==bytes([3,2,1,4])
    assert b"mips=2" in call("dds-info",dds(4,4,b"DXT1",red+red,2))
    for bad in (dds(4,4,b"DXT1",red[:-1]),dds(4097,1,b"DXT1",red),dds(4,4,b"DXT1",red,2),b"DDS "):
        call("dds-info",bad,1)
    def tga(w,h,kind,depth,desc,payload,ident=b""):
        header=struct.pack("<BBBHHBHHHHBB",len(ident),0,kind,0,0,0,0,0,w,h,depth,desc)
        return header+ident+payload
    r,g,b,w=bytes([0,0,255]),bytes([0,255,0]),bytes([255,0,0]),bytes([255,255,255])
    expected=bytes([255,0,0,255,0,255,0,255,0,0,255,255,255,255,255,255])
    for desc,pixels in ((0x20,r+g+b+w),(0,b+w+r+g),(0x30,g+r+w+b),(0x10,w+b+g+r)):
        assert call("tga-rgba",tga(2,2,2,24,desc,pixels,b"id"))==expected
    assert call("tga-rgba",tga(2,2,10,24,0x20,b"\x03"+r+g+b+w))==expected
    assert call("tga-rgba",tga(2,2,10,24,0x20,b"\x83"+r))==bytes([255,0,0,255])*4
    assert call("tga-rgba",tga(1,1,2,32,0x28,bytes([1,2,3,4])))==bytes([3,2,1,4])
    assert call("tga-rgba",tga(1,1,2,32,0x20,bytes([1,2,3,4])))==bytes([3,2,1,255])
    assert b"width=2 height=2" in call("tga-info",tga(2,2,2,24,0x20,r+g+b+w))
    for bad in (tga(2,2,10,24,0x20,b"\x84"+r),tga(2,2,2,24,0x20,r),tga(4097,1,2,24,0,r),tga(1,1,3,8,0,b"\0"),b"short"):
        call("tga-info",bad,1)
    body=name("FixtureMob")+struct.pack("<hhBiBBB",12,3,1,100,0,2,4)+b"\0"*19
    assert b"row=0 model=12 level=3 hp=100 ai=1 size=2 element=4" in call("monster-info",u32(1)+body)
    for bad in (u32(1)+body[:-1],u32(2)+body,u32(1)+body+b"\0",b"0001CBCEBC5B2784D3FC9A2A9DB84D1C3FEB6E99"+b"\0"*24):
        call("monster-info",bad,1)
    # WLD material metadata: raw names, coverage, and unassigned sentinel.
    fixed=lambda value: value.ljust(256,b"\0")
    layer=lambda tex,tile,sound: fixed(tex)+struct.pack("<f",tile)+fixed(sound)
    field=b"FLD\0"+u32(4)+b"\0"*18+bytes([0,1,0,255,1,0,0,1,255])+u32(2)
    field+=layer(b"grass.tga",4,b"walk.wav")+layer(b"rock\x81.tga",8,b"stone.wav")
    info=call("wld-materials",field)
    assert b"FLD materials=2 unassigned=2" in info
    assert b"layer=0 samples=4 tile_size=4 texture_hex=67726173732e746761" in info
    assert b"layer=1 samples=3 tile_size=8 texture_hex=726f636b812e746761" in info
    call("wld-materials",field[:-1],1)
    bad=bytearray(field);bad[26]=2
    call("wld-materials",bytes(bad),1)
    def material_call(entries,code=0):
        blob=b"";records=b""
        for filename,payload in entries:
            records+=name(filename)+struct.pack("<QII",len(blob),len(payload),0)
            blob+=payload
        saf.write_bytes(blob)
        sah.write_bytes(b"SAH"+u32(0)+u32(len(entries))+b"\0"*40+name("")+u32(len(entries))+records+u32(0)+b"\0"*8)
        result=subprocess.run([str(exe),str(sah),str(saf),"terrain-textures","map.wld","-"],capture_output=True,timeout=5)
        assert result.returncode==code,(result.returncode,result.stderr)
        return result.stdout
    material_field=b"FLD\0"+u32(4)+b"\0"*18+bytes([0,1,2,255,0,1,2,0,255])+u32(4)
    material_field+=layer(b"GRASS.TGA",4,b"")+layer(b"grass.tga",4,b"")+layer(b"rock.tga",8,b"")+layer(b"unused.tga",8,b"")
    material_entries=[("map.wld",material_field),("grass.tga",tga(1,1,2,24,0x20,r)),("grass.dds",dds(2,2,b"DXT1",red)),("rock.dds",dds(2,2,b"DXT1",red))]
    report=material_call(material_entries)
    assert b"Terrain textures=2" in report
    assert b"layer=0 texture=0 width=1 height=1" in report
    assert b"layer=1 texture=0 width=1 height=1" in report
    assert b"layer=2 texture=1 width=2 height=2" in report
    assert b"layer=3 " not in report
    material_call(material_entries[:-1],1)
    corrupt=material_entries.copy()
    corrupt[1]=("grass.tga",b"invalid")
    material_call(corrupt,1)
print("DDS, TGA, Monster.SData and WLD material fixtures passed.")
