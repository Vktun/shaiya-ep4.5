"""Synthetic-only test of the pinned Parsec integration."""
import json
import pathlib
import struct
import subprocess
import sys
import tempfile

dll = pathlib.Path(sys.argv[1]).resolve(strict=True)
with tempfile.TemporaryDirectory() as tmp:
    path = pathlib.Path(tmp) / "fixture"
    def call(kind, data, success=True):
        path.write_bytes(data)
        result = subprocess.run(["dotnet", str(dll), kind, str(path)],
                                capture_output=True, timeout=15)
        assert (result.returncode == 0) == success, (result.stdout, result.stderr)
        return json.loads(result.stdout) if success else None
    # Legacy animation: one bone, identity matrix, one quaternion and translation.
    ani = struct.pack("<IIHi16fiI4fiI3f", 0, 10, 1, -1,
                      *(float(i % 5 == 0) for i in range(16)),
                      1, 0, 0, 0, 0, 1, 1, 0, 1, 2, 3)
    result = call("ani", ani)
    assert result["roundTrip"] and result["end"] == 10
    assert result["bones"] == [{"parent": -1, "rotations": 1, "translations": 1}]
    call("ani", b"ANI_V2" + ani, False)
    call("ani", ani[:-1], False)
    call("ani", ani + b"\0", False)
    bad = bytearray(ani)
    struct.pack_into("<i", bad, 78, 2147483647)
    call("ani", bad, False)
    def name(value):
        return struct.pack("<i", len(value) + 1) + value + b"\0"
    mlt = (b"MLT" + struct.pack("<i", 1) + name(b"part.3dc") +
           struct.pack("<i", 1) + name(b"part.dds") + struct.pack("<iiii", 1, 0, 0, 2))
    result = call("mlt", mlt)
    assert result["meshes"] == ["part.3dc"] and result["textures"] == ["part.dds"]
    assert result["records"] == [{"mesh": 0, "texture": 0, "alpha": 2}]
    call("mlt", mlt[:-1], False)
    call("mlt", b"MLT" + struct.pack("<i", 2147483647), False)
    # MO2: one record, nine animation references, four sounds, four effects.
    refs = [b"walk.ani", b"run.ani", b"attack.ani", b"", b"", b"die.ani",
            b"", b"", b"idle.ani", b"attack.wav", b"", b"", b"", b"hit.eft", b"", b"", b""]
    mon = (b"MO2" + struct.pack("<i", 1) + name(b"fixture") + b"\x07" +
           b"".join(name(ref) for ref in refs) + struct.pack("<i", 1) +
           name(b"mob.3dc") + name(b"mob.dds") + struct.pack("<fiii", 2.5, 1, 3, 9))
    result = call("mon", mon)
    assert result["roundTrip"] and result["signature"] == "MO2"
    mob = result["records"][0]
    assert mob["index"] == 0 and mob["name"] == "fixture" and mob["height"] == 2.5
    assert mob["animations"]["jumpAttack1"] == "attack.ani"
    assert mob["animations"]["idle"] == "idle.ani"
    assert mob["sounds"]["attack1"] == "attack.wav" and mob["effects"]["attack1"] == "hit.eft"
    assert mob["objects"] == [{"mesh": "mob.3dc", "texture": "mob.dds"}]
    assert mob["boneEffects"] == [{"bone": 3, "effect": 9}]
    for bad in (b"MO4"+mon[3:], b"BAD"+mon[3:], mon[:-1], mon+b"\0",
                b"MO2"+struct.pack("<i",2147483647)):
        call("mon", bad, False)
    # Fixed record body: 31 bytes after the name.
    body = struct.pack("<hhBiBBBiBiB7Bh", 1, 12, 3, 1500, 0, 2, 4,
                       1000, 2, 500, 3, 1, 2, 3, 4, 5, 6, 7, 90)
    monsters = struct.pack("<i", 2) + name(b"mob-a") + body + name(b"mob-b") + body
    result = call("monster", monsters)
    assert result["roundTrip"] and len(result["records"]) == 2
    record = result["records"][0]
    assert record["modelId"] == 1 and record["hp"] == 1500 and record["level"] == 12
    assert record["normalTime"] == 1000 and record["chaseTime"] == 500
    assert record["attackAni3"] == 6 and record["questItemId"] == 90
    for bad in (monsters[:-1], monsters+b"\0", struct.pack("<i",2147483647),
                b"0001CBCEBC5B2784D3FC9A2A9DB84D1C3FEB6E99"+b"\0"*24):
        call("monster", bad, False)
    # Run the separate explicit-index audit on the same synthetic files.
    monster_path = path.with_name("Monster.SData")
    mon_path = path.with_name("monster.MON")
    monster_path.write_bytes(monsters)
    mon_path.write_bytes(mon)
    audit = pathlib.Path(__file__).resolve().parents[1] / "tools/parsec-probe/audit_models.py"
    def cross(base):
        result = subprocess.run([sys.executable,str(audit),str(dll),str(monster_path),
                                 str(mon_path),"--index-base",str(base)],
                                capture_output=True,timeout=30)
        return result, json.loads(result.stdout)
    result, report = cross(1)
    assert result.returncode == 0 and report["resolved"] == 2 and report["unresolved"] == []
    result, report = cross(0)
    assert result.returncode == 1 and report["resolved"] == 0 and len(report["unresolved"]) == 2
print("Pinned Parsec ANI/MLT/MON/Monster.SData adapter smoke passed.")
