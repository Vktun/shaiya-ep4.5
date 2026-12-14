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
print("Pinned Parsec ANI/MLT adapter smoke passed.")
