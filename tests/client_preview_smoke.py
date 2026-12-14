"""Windows WARP render readback: synthetic triangle and red DDS texture."""
import pathlib
import struct
import subprocess
import sys
import tempfile

exe = pathlib.Path(sys.argv[1]).resolve(strict=True)
def u32(v): return struct.pack("<I", v)
def name(s):
    b=s.encode("ascii")+b"\0"
    return u32(len(b))+b
mesh=name("fixture.dds")+u32(3)+b"".join(
    struct.pack("<8f",x,y,0,0,0,1,0,0) for x,y in [(-1,-1),(1,-1),(0,1)]
)+u32(1)+struct.pack("<3H",0,1,2)
dds=bytearray(128);dds[:4]=b"DDS "
for k,v in {4:124,8:0x1007,12:1,16:1,76:32,80:0x41,88:32,92:0xff0000,96:0xff00,
            100:0xff,104:0xff000000,108:0x1000}.items():
    struct.pack_into("<I",dds,k,v)
texture=bytes(dds)+bytes([0,0,255,255])
with tempfile.TemporaryDirectory() as tmp:
    root=pathlib.Path(tmp);sah=root/"data.sah";saf=root/"data.saf"
    terrain=b"FLD\0"+u32(4)+struct.pack("<9h",0,100,200,300,400,500,600,700,800)+b"\xff"*9+u32(0)
    grid=131
    region=b"FLD\0"+u32(260)+b"\0\0"*(grid*grid)+b"\xff"*(grid*grid)+u32(0)
    # A 2048x1024 RGBA DDS exceeds the old 4 MiB multi-patch budget.
    large_dds=bytearray(dds)
    struct.pack_into("<II",large_dds,12,1024,2048)
    large_texture=bytes(large_dds)+bytes([0,0,255,255])*(2048*1024)
    saf.write_bytes(mesh+texture+terrain+region+large_texture)
    rec=lambda p,o,n:name(p)+struct.pack("<QII",o,n,0)
    sah.write_bytes(b"SAH"+u32(0)+u32(5)+b"\0"*40+name("")+u32(5)+
        rec("triangle.3do",0,len(mesh))+rec("fixture.dds",len(mesh),len(texture))+rec("field.wld",len(mesh)+len(texture),len(terrain))+rec("region.wld",len(mesh)+len(texture)+len(terrain),len(region))+rec("large.dds",len(mesh)+len(texture)+len(terrain)+len(region),len(large_texture))+u32(0)+b"\0"*8)
    viewer=len(sys.argv)>2 and sys.argv[2]=="viewer"
    args=[str(exe),str(sah),str(saf),"3do","triangle.3do","fixture.dds"]
    if viewer: args.append("--smoke")
    result=subprocess.run(args,
                          capture_output=True,timeout=25)
    assert result.returncode==0,result.stderr
    if viewer:
        assert b"Viewer presented 2 frames" in result.stdout,result.stdout
        result=subprocess.run([str(exe),str(sah),str(saf),"wld","region.wld","large.dds","0","0","130","130","--smoke"],capture_output=True,timeout=25)
        assert result.returncode==0,result.stderr
        assert b"Viewer presented 2 frames" in result.stdout and b"patches=4" in result.stdout,result.stdout
        print("Win32 model and multi-patch terrain viewer smoke passed.")
        sys.exit(0)
    header=b"P6\n128 128\n255\n"
    assert result.stdout.startswith(header)
    rgb=result.stdout[len(header):]
    assert len(rgb)==128*128*3
    def pixel(x,y): return rgb[(y*128+x)*3:(y*128+x)*3+3]
    assert pixel(64,64)==b"\xff\x00\x00"
    assert pixel(0,0)==b"\0"*3
    assert sum(rgb[i:i+3]==b"\xff\x00\x00" for i in range(0,len(rgb),3))>3000
    print("Direct3D11 WARP indexed triangle, texture upload, shader draw and readback passed.")
    result=subprocess.run([str(exe),str(sah),str(saf),"wld","field.wld","fixture.dds","0","0","2","2"],
                          capture_output=True,timeout=25)
    assert result.returncode==0,result.stderr
    assert result.stdout.startswith(header)
    rgb=result.stdout[len(header):]
    assert len(rgb)==128*128*3
    assert pixel(64,64)==b"\xff\x00\x00" and pixel(0,0)==b"\0"*3
    assert sum(rgb[i:i+3]==b"\xff\x00\x00" for i in range(0,len(rgb),3))>8000
    print("Direct3D11 WARP FLD terrain patch preview passed.")
    result=subprocess.run([str(exe),str(sah),str(saf),"wld-region","region.wld","large.dds","0","0","130","130"],capture_output=True,timeout=25)
    assert result.returncode==0,result.stderr
    assert result.stdout.startswith(header)
    rgb=result.stdout[len(header):]
    assert len(rgb)==128*128*3
    # All four quadrants and central seam must survive the shared frame.
    for x,y in [(40,40),(40,85),(85,40),(85,85),(64,64)]:
        assert pixel(x,y)==b"\xff\x00\x00",(x,y,pixel(x,y))
    assert pixel(0,0)==b"\0"*3
    print("Direct3D11 WARP multi-patch terrain readback passed.")
