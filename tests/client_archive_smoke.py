"""Synthetic plain SAH/SAF format fixtures, no game assets."""
import hashlib
import pathlib
import struct
import subprocess
import sys
import tempfile

exe = pathlib.Path(sys.argv[1]).resolve(strict=True)

def u32(n):
    return struct.pack("<I", n)

def name(text):
    raw = text.encode("ascii") + b"\0"
    return u32(len(raw)) + raw

def file(text, offset, size, version=7):
    return name(text) + struct.pack("<QII", offset, size, version)

def folder(text, files=(), children=()):
    return name(text) + u32(len(files)) + b"".join(files) + u32(len(children)) + b"".join(children)

def index(root, count, trailer=b"\0"*8):
    return b"SAH" + u32(0) + u32(count) + b"\0"*40 + root + trailer

with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)
    sah, saf = root/"data.sah", root/"data.saf"
    payload = b"\x00\r\n\xffABC"
    saf.write_bytes(payload)
    good = index(folder("", [file("empty", 7, 0)], [folder("Character", [file("hero.3DC", 0, 7)])]), 2)
    sah.write_bytes(good)
    def call(*args, code=0):
        result = subprocess.run([str(exe), str(sah), str(saf), *args], capture_output=True, timeout=5)
        assert result.returncode == code, (args, result.returncode, result.stderr)
        return result.stdout
    assert b"files=2" in call("list")
    assert b"offset=0 size=7 version=7" in call("stat", "character\\HERO.3dc")
    assert call("read", "CHARACTER/hero.3dc") == payload
    assert call("sha256", "character/hero.3dc").strip().decode() == hashlib.sha256(payload).hexdigest()
    assert call("sha256", "empty").strip().decode() == hashlib.sha256(b"").hexdigest()
    for bad in ("../empty", "Character/../empty", "/empty", "C:empty", "Character//hero.3dc", "missing"):
        call("read", bad, code=1)
    assert sah.read_bytes() == good and saf.read_bytes() == payload
    for bad in (
        b"XXX"+good[3:],
        good[:54],
        good[:-1],
        good+b"\0",
        index(folder("", [file("a", 6, 2)]),1),
        index(folder("", [file("a", 2**64-1, 1)]),1),
        index(folder("", [file("a", 0, 1),file("A", 1, 1)]),2),
        index(folder("", [file("..", 0, 1)]),1),
        index(folder("", [file("a/b", 0, 1)]),1),
        index(folder("", [file("a", 0, 1)]),2),
        index(folder("", [file("A",0,1)], [folder("a")]),1),
        index(folder(""),0, b"badtrail"),
    ):
        sah.write_bytes(bad)
        call("list", code=1)
    nested=folder("end")
    for _ in range(33):
        nested=folder("sub", children=[nested])
    sah.write_bytes(index(folder("",children=[nested]),0))
    call("list", code=1)
    # 64-bit offset beyond 4 GiB: sparse fixture on POSIX, avoid massive
    # allocated test file on Windows.
    if sys.platform.startswith("linux"):
        with saf.open("wb") as f:
            f.seek(2**32 + 17)
            f.write(b"Z")
        sah.write_bytes(index(folder("",[file("far",2**32+17,1)]),1))
        assert call("read","far")==b"Z"
print("Plain SAH/SAF index, byte reads, 64-bit ranges and malformed fixtures passed.")
