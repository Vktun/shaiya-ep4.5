"""Synthetic WLD building with two SMOD material surfaces."""
import pathlib
import struct
import subprocess
import sys
import tempfile
viewer,decode=(pathlib.Path(x).resolve(strict=True) for x in sys.argv[1:3])
def u32(v): return struct.pack("<I",v)
def fixed(s): return s.encode("ascii").ljust(256,b"\0")
def name(s): return u32(len(s)+1)+s.encode("ascii")+b"\0"
def vec(*v): return struct.pack("<3f",*v)
def surface(n,dx):
    return name(n)+u32(3)+b"".join(vec(x+dx,y,z)+vec(0,1,0)+u32(0xffffffff)+struct.pack("<2f",0,0)
        for x,y,z in [(0,0,0),(1,0,0),(0,1,1)])+u32(1)+struct.pack("<3H",0,1,2)
smod=vec(0,0,0)+struct.pack("<f",3)+vec(-1,-1,-1)+vec(3,3,3)+u32(2)+surface("one.tga",0)+surface("two.tga",1)+vec(0,0,0)+vec(1,1,1)+u32(0)
wld=b"FLD\0"+u32(4)+b"\0"*18+b"\xff"*9+u32(0)+fixed("")+u32(1)+fixed("house.smod")+u32(1)+u32(0)+vec(1,-199,1)+vec(0,0,1)+vec(0,1,0)+b"\0"*48
def dds(pixel):
    a=bytearray(128);a[:4]=b"DDS "
    for k,v in {4:124,8:0x1007,12:1,16:1,76:32,80:0x41,88:32,92:0xff0000,96:0xff00,100:0xff,104:0xff000000,108:0x1000}.items():
        struct.pack_into("<I",a,k,v)
    return bytes(a)+bytes(pixel)
with tempfile.TemporaryDirectory() as tmp:
    root=pathlib.Path(tmp);sah=root/"data.sah";saf=root/"data.saf"
    assets=[("field.wld",wld),("house.smod",smod),("ground.dds",dds([0,255,0,255])),
        ("one.dds",dds([0,0,255,255])),("two.dds",dds([255,0,0,255]))]
    payload=b"";records=b""
    for path,data in assets:
        records+=name(path)+struct.pack("<QII",len(payload),len(data),0);payload+=data
    saf.write_bytes(payload);sah.write_bytes(b"SAH"+u32(0)+u32(len(assets))+b"\0"*40+name("")+u32(len(assets))+records+u32(0)+b"\0"*8)
    def run(exe,*args,code=0):
        r=subprocess.run([str(exe),str(sah),str(saf),*args],capture_output=True,timeout=25)
        assert r.returncode==code,(r.stdout,r.stderr)
        return r.stdout
    assert b"SMOD surfaces=2 collision=0" in run(decode,"smod-info","house.smod")
    assert b"building=0 asset=0" in run(decode,"wld-objects","field.wld")
    args=["wld-building","field.wld","ground.dds","0","0","2","2","0","house.smod","one.dds","two.dds"]
    assert b"patches=3" in run(viewer,*args,"--smoke")
    run(viewer,*args[:-1],"--smoke",code=1)
print("WLD building placement and two-material window draw passed.")
