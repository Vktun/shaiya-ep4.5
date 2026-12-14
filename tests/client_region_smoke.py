"""Synthetic archive: repeated WLD buildings share decoded model and DDS resources."""
import pathlib
import struct
import subprocess
import sys
import tempfile

decode=pathlib.Path(sys.argv[1]).resolve(strict=True)
viewer=pathlib.Path(sys.argv[2]).resolve(strict=True) if len(sys.argv)>2 else None
def u32(v): return struct.pack("<I",v)
def name(s): return u32(len(s)+1)+s.encode("ascii")+b"\0"
def fixed(s): return s.encode("ascii").ljust(256,b"\0")
def vec(*v): return struct.pack("<3f",*v)
def instance(x,z): return u32(0)+vec(x,-199,z)+vec(0,0,1)+vec(0,1,0)
def field(asset):
    return (b"FLD\0"+u32(8)+b"\0"*50+b"\xff"*25+u32(0)+fixed("")+
            u32(1)+fixed(asset)+u32(3)+instance(1,1)+instance(3,3)+instance(7,7)+b"\0"*48)
def surface(texture):
    return name(texture)+u32(3)+b"".join(vec(x,y,z)+vec(0,1,0)+u32(0xffffffff)+struct.pack("<2f",0,0)
        for x,y,z in [(0,0,0),(1,0,0),(0,1,1)])+u32(1)+struct.pack("<3H",0,1,2)
def model(texture):
    return vec(0,0,0)+struct.pack("<f",2)+vec(-1,-1,-1)+vec(2,2,2)+u32(1)+surface(texture)+vec(0,0,0)+vec(1,1,1)+u32(0)
def dds(pixel):
    a=bytearray(128);a[:4]=b"DDS "
    for k,v in {4:124,8:0x1007,12:1,16:1,76:32,80:0x41,88:32,92:0xff0000,96:0xff00,100:0xff,104:0xff000000,108:0x1000}.items():
        struct.pack_into("<I",a,k,v)
    return bytes(a)+bytes(pixel)
def folder(label,files,children):
    return name(label)+u32(len(files))+b"".join(files)+u32(len(children))+b"".join(children)
with tempfile.TemporaryDirectory() as tmp:
    root=pathlib.Path(tmp);sah=root/"data.sah";saf=root/"data.saf"
    def archive(asset="HOUSE.SMOD",texture="Wall.TGA",include_texture=True):
        payload=bytearray()
        count=0
        def record(path,data):
            offset=len(payload);payload.extend(data)
            return name(path)+struct.pack("<QII",offset,len(data),0)
        files=[record("field.wld",field(asset)),record("ground.dds",dds([0,255,0,255]))]
        models=[record("house.smod",model(texture))]
        textures=[record("wall.dds",dds([0,0,255,255]))] if include_texture else []
        # Same basename elsewhere must not be used as fallback.
        wrong=[record("wall.dds",dds([255,0,0,255]))]
        count=len(files)+len(models)+len(textures)+len(wrong)
        tree=folder("",files,[folder("building",models,[]),folder("textures",textures,[]),folder("unrelated",wrong,[])])
        saf.write_bytes(payload)
        sah.write_bytes(b"SAH"+u32(0)+u32(count)+b"\0"*40+tree+b"\0"*8)
    def run(exe,*args,code=0):
        r=subprocess.run([str(exe),str(sah),str(saf),*args],capture_output=True,timeout=25)
        assert r.returncode==code,(r.returncode,r.stdout,r.stderr)
        return r.stdout
    args=["field.wld","ground.dds","0","0","2","2","building","textures"]
    archive()
    assert b"Region buildings=2 models=1 textures=2 draws=3" in run(decode,"region-info",*args)
    if viewer:
        output=run(viewer,"wld-scene",*args,"--smoke")
        assert b"Region buildings=2 models=1 textures=2 draws=3" in output and b"patches=3" in output
    archive(include_texture=False)
    run(decode,"region-info",*args,code=1)
    archive(asset="../house.smod")
    run(decode,"region-info",*args,code=1)
    archive(texture="../wall.tga")
    run(decode,"region-info",*args,code=1)
    archive()
    run(decode,"region-info",*args[:-1],"../textures",code=1)
print("Building region resolution, cache reuse, region filtering and strict failure passed.")
