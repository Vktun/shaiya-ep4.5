"""Four-corner terrain diagnostic: independently generated WLD and tiny textures."""
import pathlib
import struct
import subprocess
import sys
import tempfile

decode=pathlib.Path(sys.argv[1]).resolve(strict=True)
preview,viewer=(pathlib.Path(p).resolve(strict=True) for p in sys.argv[2:4]) if len(sys.argv)==4 else (None,None)
def u32(v): return struct.pack("<I",v)
def fixed(s): return s.encode("ascii").ljust(256,b"\0")
def name(s): return u32(len(s)+1)+s.encode("ascii")+b"\0"
def dds(bgra):
    a=bytearray(128);a[:4]=b"DDS "
    for k,v in {4:124,8:0x1007,12:1,16:1,76:32,80:0x41,88:32,92:0xff0000,96:0xff00,100:0xff,104:0xff000000,108:0x1000}.items():
        struct.pack_into("<I",a,k,v)
    return bytes(a)+bytes(bgra)
def tga(bgr):
    a=bytearray(18);a[2]=2;struct.pack_into("<HH",a,12,1,1);a[16]=24;a[17]=0x20
    return bytes(a)+bytes(bgr)
def field(sentinel=False,bad_tile=False,grid=9):
    indices=bytearray([255]*(grid*grid))
    if not sentinel:
        indices[0]=indices[8]=0
        indices[8*grid]=indices[8*grid+8]=1
        if grid>9:
            indices[grid-1]=0
            indices[8*grid+grid-1]=1
            indices[(grid-1)*grid]=indices[(grid-1)*grid+8]=indices[grid*grid-1]=0
    layers=fixed("RED.TGA")+struct.pack("<f",0 if bad_tile else 16)+fixed("")
    layers+=fixed("blue.tga")+struct.pack("<f",16)+fixed("")
    return (b"FLD\0"+u32((grid-1)*2)+b"\0"*(2*grid*grid)+indices+u32(2)+layers
            +fixed("")+b"\0"*56)
with tempfile.TemporaryDirectory() as tmp:
    root=pathlib.Path(tmp);sah=root/"data.sah";saf=root/"data.saf"
    def archive(sentinel=False,missing=False,bad_tile=False,grid=9):
        payload=bytearray()
        def record(path,data):
            off=len(payload);payload.extend(data)
            return name(path)+struct.pack("<QII",off,len(data),0)
        def folder(label,records,children):
            return name(label)+u32(len(records))+b"".join(records)+u32(len(children))+b"".join(children)
        top=[record("field.wld",field(sentinel,bad_tile,grid)),record("fallback.dds",dds([0,255,0,255]))]
        # RED.TGA resolves exactly; blue.tga deliberately has only a .dds.
        layers=[record("red.tga",tga([0,0,255]))]
        if not missing: layers.append(record("blue.dds",dds([255,0,0,255])))
        unrelated=[record("blue.dds",dds([0,255,0,255]))]
        tree=folder("",top,[folder("terrain",layers,[]),folder("other",unrelated,[])])
        saf.write_bytes(payload);sah.write_bytes(b"SAH"+u32(0)+u32(len(top)+len(layers)+len(unrelated))+b"\0"*40+tree+b"\0"*8)
    def run(exe,*args,code=0):
        r=subprocess.run([str(exe),str(sah),str(saf),*args],capture_output=True,timeout=25)
        assert r.returncode==code,(r.returncode,r.stdout[:120],r.stderr)
        return r.stdout
    args=["field.wld","fallback.dds","0","0","8","8"]
    archive()
    raw=run(decode,"layer-rgba",*args,"terrain")
    assert len(raw)==32*32*4
    def pixel(data,x,y,w=32): return data[(y*w+x)*4:(y*w+x)*4+4]
    assert pixel(raw,0,0)==bytes([251,0,4,255])
    assert pixel(raw,15,16)==bytes([131,0,124,255])
    assert pixel(raw,31,31)==bytes([4,0,251,255])
    crop=run(decode,"layer-rgba","field.wld","fallback.dds","2","1","4","3","terrain")
    assert len(crop)==16*12*4
    for y in range(12):
        for x in range(16):
            assert pixel(crop,x,y,16)==pixel(raw,x+8,y+4)
    assert b"Region buildings=0 models=0 textures=1 draws=1" in run(decode,"region-layered-info",*args,"-","-","terrain")
    if preview:
        ppm=run(preview,"wld-layered",*args,"terrain")
        header=b"P6\n128 128\n255\n";assert ppm.startswith(header)
        rgb=ppm[len(header):];assert len(rgb)==128*128*3
        def screen(x,y): return rgb[(y*128+x)*3:(y*128+x)*3+3]
        left,right=screen(40,64),screen(88,64)
        assert left[0]>left[2] and right[2]>right[0] and screen(0,0)==b"\0"*3,(left,right)
        assert b"patches=1" in run(viewer,"wld-layered",*args,"-","-","terrain","--smoke")
    # Partial terminal 8-cell block: map has 10 cells, not a multiple of 8.
    archive(grid=11)
    edge=run(decode,"layer-rgba","field.wld","fallback.dds","8","8","2","2","terrain")
    assert len(edge)==8*8*4
    assert pixel(edge,0,0,8)==bytes([16,0,239,255])
    assert pixel(edge,7,7,8)==bytes([239,0,16,255])
    whole=run(decode,"layer-rgba","field.wld","fallback.dds","0","0","10","10","terrain")
    for y in range(8):
        for x in range(8):
            assert pixel(edge,x,y,8)==pixel(whole,x+32,y+32,40)
    run(decode,"layer-rgba","field.wld","fallback.dds","9","9","2","2","terrain",code=1)
    archive(sentinel=True)
    assert run(decode,"layer-rgba",*args,"terrain")==bytes([0,255,0,255])*(32*32)
    archive(missing=True)
    run(decode,"layer-rgba",*args,"terrain",code=1)
    archive(bad_tile=True)
    run(decode,"layer-rgba",*args,"terrain",code=1)
    archive()
    run(decode,"layer-rgba",*args,"../terrain",code=1)
print("WLD four-corner diagnostic material blend, exact/fallback assets and crop consistency passed.")
