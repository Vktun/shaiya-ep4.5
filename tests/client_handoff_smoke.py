"""Actual TCP client through a synthetic peer; no reference code, SQL or assets."""
import socket
import subprocess
import sys
from pathlib import Path

client, fixture = [str(Path(arg).resolve(strict=True)) for arg in sys.argv[1:3]]

def listener():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    s.listen(1)
    s.settimeout(6)
    return s

def exact(conn, count):
    result = bytearray()
    while len(result) < count:
        data = conn.recv(count - len(result))
        if not data:
            raise AssertionError("Premature close")
        result.extend(data)
    return bytes(result)

def packet(conn):
    size = int.from_bytes(exact(conn, 2), "little")
    if not 2 <= size <= 2048:
        raise AssertionError("Bad frame")
    return exact(conn, size - 2)

def emit(conn, data):
    framed = (len(data) + 2).to_bytes(2, "little") + data
    conn.sendall(framed[:1])
    conn.sendall(framed[1:])

def line(peer):
    value = peer.stdout.readline().strip()
    if not value:
        raise AssertionError("Peer stopped")
    return value

def forward_in(conn, peer):
    peer.stdin.write(packet(conn).hex() + "\n")
    peer.stdin.flush()

def forward_out(conn, peer):
    emit(conn, bytes.fromhex(line(peer)))

mode = sys.argv[3] if len(sys.argv) > 3 else 'roster'
creation = mode in ('create', 'reject')
verification = mode in ('verify', 'verify-mismatch')
zone_xor = mode in ('zone-xor', 'zone-xor-missing-self')
zone = mode in ('zone', 'zone-missing-self') or zone_xor
selection = mode in ('select', 'select-mismatch') or zone
with listener() as login, listener() as world:
    peer = subprocess.Popen([fixture, mode], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, text=True)
    args = [client, "--create-test" if creation else "--verify-created" if verification else ("--zone-xor-test" if zone_xor else "--zone-test") if zone else "--select-test" if selection else "--roster", str(login.getsockname()[1]),
            str(world.getsockname()[1]), "0"]
    if creation:
        args += ["0","2","0","1","1","2","3","0","0","FixtureHero"]
    if verification:
        args += ["1", "2", "42", "73", "FixtureHero"]
    if selection:
        args += ["2", "42", "73"]
    app = subprocess.Popen(args,
                           stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                           stderr=subprocess.PIPE, text=True)
    try:
        app.stdin.write("TestUser\nFixture123\n")
        app.stdin.flush()
        with login.accept()[0] as conn:
            conn.settimeout(6)
            forward_out(conn, peer)
            forward_in(conn, peer)
            forward_in(conn, peer)
            forward_out(conn, peer)
            forward_out(conn, peer)
            forward_in(conn, peer)
            forward_out(conn, peer)
            forward_in(conn, peer)
            assert line(peer) == "CLOSE"
        with world.accept()[0] as conn:
            conn.settimeout(6)
            forward_in(conn, peer)
            for _ in range(7):
                forward_out(conn, peer)
            if creation:
                forward_in(conn, peer)  # country
                forward_in(conn, peer)  # create
                forward_out(conn, peer)  # result
                if mode != "reject":
                    for _ in range(5):
                        forward_out(conn, peer)
            if selection:
                forward_in(conn, peer)
                for _ in range(2 if mode == "select-mismatch" else 8):
                    forward_out(conn, peer)
            if zone:
                forward_in(conn, peer)
                for _ in range(3):
                    forward_out(conn, peer)
            if mode not in ("verify-mismatch", "select-mismatch", "zone-missing-self", "zone-xor-missing-self"):
                forward_in(conn, peer)
                assert line(peer) == "CLOSE"
        stdout, stderr = app.communicate(timeout=8)
        _, peer_stderr = peer.communicate(timeout=8)
        assert peer.returncode == 0, peer_stderr
        if mode in ("zone-missing-self", "zone-xor-missing-self"):
            assert app.returncode == 2, stdout
            assert "without self view and speed" in stderr, stderr
            assert "Initial zone snapshot observed" not in stdout
        elif mode == "select-mismatch":
            assert app.returncode == 2, stdout
            assert "wrong identity" in stderr, stderr
            assert "Character preparation markers received" not in stdout
        elif mode == "verify-mismatch":
            assert app.returncode == 2, stdout
            assert "Persisted country differs" in stderr, stderr
            assert "Fresh login roster identity and country verified" not in stdout
        elif mode == "reject":
            assert app.returncode == 1, stderr
            assert "Create rejected" in stderr
            assert "Creation response and refreshed roster verified" not in stdout
        else:
            assert app.returncode == 0, stderr
            assert "Slot 2 CharID=73 level=1 map=7" in stdout, stdout
            assert stdout.count(" empty") == 4
            if zone:
                assert "Initial zone snapshot observed. CharID=73 Position=1,0,0 AttackSpeed=3 MoveSpeed=4 Weather=1" in stdout, stdout
                assert "Zone observation closed; full admission and native cipher boundary unverified" in stdout
                assert ("Receive profile=XOR" if zone_xor else "Receive profile=AES") in stdout
            else:
                assert "Five-slot roster received; world session closed" in stdout
            if creation:
                assert "Creation response and refreshed roster verified" in stdout
            if selection:
                assert "Character preparation markers received. MaxHP=100 MaxMP=50 MaxSP=75" in stdout
            if verification:
                assert "Fresh login roster identity and country verified" in stdout
        assert "Fixture123" not in stdout + stderr
    finally:
        for process in (app, peer):
            if process.poll() is None:
                process.kill()
            process.communicate()
print("Actual client TCP login, handoff, five-slot roster and close fixture passed.")
