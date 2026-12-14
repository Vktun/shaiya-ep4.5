"""Synthetic VAni frames and WTR metadata; no game resources."""
import pathlib
import struct
import subprocess
import sys
import tempfile

decode=pathlib.Path(sys.argv[1]).resolve(strict=True)
viewer=pathlib.Path(sys.argv[2]).resolve(strict=True) if len(sys.argv)==3 else None
def u32(n): return struct.pack("<I",n)
def vec(*xyz): return struct.pack("<3f",*xyz)
def fixed(s): return s.encode("ascii").ljust(256,b"\0")
def name(s): return u32(len(s)+1)+s.encode("ascii")+b"\0"
def box(): return vec(-1,-1,-1)+vec(3,3,3)
def vertex(x,y,z):
    return vec(x,y,z)+vec(0,0,1)+u32(0xffffffff)+struct.pack("<2f",0,0)
def animation():
    return (vec(0,0,0)+struct.pack("<f",3)+box()+u32(1)+u32(2)+u32(0)+
            name("leaf.dds")+u32(1)+struct.pack("<3H",0,1,2)+u32(3)+
            b"".join(vertex(x,y,z) for shift in (0,1) for x,y,z in [(shift,0,0),(shift+1,0,0),(shift,1,1)])+
            box()+u32(0))
def field():
    prefix=b"FLD\0"+u32(8)+b"\0"*50+b"\xff"*25+u32(0)+fixed("water.wtr")
    group=u32(1)+fixed("leaf.vani")+u32(1)+u32(0)+vec(2,-199,2)+vec(0,0,1)+vec(0,1,0)
    return prefix+b"\0"*32+group+b"\0"*16
def dds():
    a=bytearray(128);a[:4]=b"DDS "
    for k,v in {4:124,8:0x1007,12:1,16:1,76:32,80:0x41,88:32,92:0xff0000,96:0xff00,100:0xff,104:0xff000000,108:0x1000}.items():
        struct.pack_into("<I",a,k,v)
    return bytes(a)+b"\0\xff\0\xff"
with tempfile.TemporaryDirectory() as tmp:
    root=pathlib.Path(tmp);sah=root/"data.sah";saf=root/"data.saf"
    anim=animation()
    water=struct.pack("<fII",2.5,7,9)+u32(2)+fixed("a.tga")+fixed("b.dds")
    def archive(model=anim,wtr=water):
        assets=[("field.wld",field()),("leaf.vani",model),("water.wtr",wtr),("leaf.dds",dds()),("ground.dds",dds())]
        payload=bytearray();records=b""
        for path,data in assets:
            records+=name(path)+struct.pack("<QII",len(payload),len(data),0);payload.extend(data)
        saf.write_bytes(payload)
        sah.write_bytes(b"SAH"+u32(0)+u32(len(assets))+b"\0"*40+name("")+u32(len(assets))+records+u32(0)+b"\0"*8)
    def run(exe,*args,code=0):
        r=subprocess.run([str(exe),str(sah),str(saf),*args],capture_output=True,timeout=25)
        assert r.returncode==code,(r.returncode,r.stdout[:120],r.stderr)
        return r.stdout
    archive()
    assert b"VAni frames=2 selected=1 surfaces=1" in run(decode,"vani-info","leaf.vani","1")
    zero=run(decode,"vani-obj","leaf.vani","0")
    one=run(decode,"vani-obj","leaf.vani","1")
    assert b"v 0 0 0" in zero and b"v 2 0 0" in one and zero!=one
    assert b"f 1/1/1 2/2/2 3/3/3" in one
    assert b"WTR textures=2 unknown1=2.5 unknown2=7 unknown3=9" in run(decode,"wtr-info","water.wtr")
    run(decode,"vani-info","leaf.vani","2",code=1)
    run(decode,"vani-info","leaf.vani","-1",code=1)
    if viewer:
        args=["wld-vani","field.wld","ground.dds","0","0","4","4","4","0","leaf.vani","1","leaf.dds"]
        assert b"patches=2" in run(viewer,*args,"--smoke")
        run(viewer,*args[:-1],"--smoke",code=1)
    archive(model=anim[:-1]);run(decode,"vani-info","leaf.vani","0",code=1)
    bad=bytearray(anim);struct.pack_into("<H",bad,52+len(name("leaf.dds"))+4,3)
    archive(model=bytes(bad));run(decode,"vani-info","leaf.vani","0",code=1)
    archive(wtr=water[:-1]);run(decode,"wtr-info","water.wtr",code=1)
print("VAni frame selection, full-record validation, WTR metadata and placement fixtures passed.")
