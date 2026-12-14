"""Synthetic legacy mesh layout and archive-to-OBJ tests."""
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

def vertex(x,y,skin):
    p=struct.pack("<3f",x,y,0)
    if skin: p+=struct.pack("<f4B",0.75,0,1,2,0)
    return p+struct.pack("<5f",0,0,1,x,y)

def geometry(skin,face=(0,1,2)):
    return u32(3)+b"".join(vertex(x,y,skin) for x,y in [(0,0),(1,0),(0,1)])+u32(1)+struct.pack("<3H",*face)

with tempfile.TemporaryDirectory() as directory:
    root=pathlib.Path(directory);sah=root/"data.sah";saf=root/"data.saf"
    def call(command,blob,code=0):
        saf.write_bytes(blob)
        rec=name("mesh")+struct.pack("<QII",0,len(blob),0)
        sah.write_bytes(b"SAH"+u32(0)+u32(1)+b"\0"*40+name("")+u32(1)+rec+u32(0)+b"\0"*8)
        r=subprocess.run([str(exe),str(sah),str(saf),command,"mesh"],capture_output=True,timeout=5)
        assert r.returncode==code,(command,r.returncode,r.stderr)
        return r.stdout
    obj=name("test.dds")+geometry(False)
    assert b"vertices=3 triangles=1 bones=0" in call("3do-info",obj)
    raw=call("3do-obj",obj)
    assert b"v 1 0 0" in raw and b"vt 0 1" in raw and b"f 1/1/1 2/2/2 3/3/3" in raw
    matrix=struct.pack("<16f",*(float(i%5==0) for i in range(16)))
    skeletal=u32(0)+u32(3)+matrix*3+geometry(True)
    assert b"vertices=3 triangles=1 bones=3" in call("3dc-info",skeletal)
    cape=u32(0)+geometry(True)
    assert b"vertices=3 triangles=1 bones=0" in call("cape-info",cape)
    assert b"f 1/1/1 2/2/2 3/3/3" in call("3dc-obj",skeletal)
    for bad in (obj[:-1],obj+b"\0",name("test.dds")+geometry(False,(0,1,3)),
                name("test.dds")+u32(65537),name("test.dds")+u32(1)+vertex(float("nan"),0,False)+u32(0)):
        call("3do-info",bad,1)
    call("3dc-info",u32(444)+skeletal[4:],1)
    call("3dc-info",cape,1)
    call("cape-info",skeletal,1)
    invalid=bytearray(skeletal);struct.pack_into("<f",invalid,4+4+3*64+4+12,2.0)
    call("3dc-info",bytes(invalid),1)
print("Legacy 3DO, 3DC and cape mesh fixtures passed.")
