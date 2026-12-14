import socket
import subprocess
import sys
import threading
from pathlib import Path

exe = Path(sys.argv[1]).resolve(strict=True)

def exercise(payload, expected):
    errors = []
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        listener.settimeout(8)
        port = listener.getsockname()[1]
        def server():
            try:
                with listener.accept()[0] as conn:
                    # Deliberately split the length header from the payload.
                    for chunk in (payload[:1], payload[1:2], payload[2:30], payload[30:]):
                        if chunk:
                            conn.sendall(chunk)
            except Exception as exc:
                errors.append(exc)
        worker = threading.Thread(target=server)
        worker.start()
        try:
            result = subprocess.run([str(exe), "--greeting-only", str(port)],
                                    capture_output=True, text=True, timeout=12)
            if result.returncode != expected:
                raise AssertionError(result.stderr)
        finally:
            worker.join(9)
        if worker.is_alive() or errors:
            raise AssertionError("Synthetic TCP peer failed")

greeting = bytearray(197)
greeting[:9] = bytes([1, 0xa1, 0, 4, 128, 1, 0, 1, 0])
# Shape-only fixture, not a genuine RSA server; never used for credentials.
greeting[69:] = b"\xff" * 128
exercise((199).to_bytes(2,"little") + greeting, 0)
greeting[1] = 0
exercise((199).to_bytes(2,"little") + greeting, 2)
exercise(b"\x01\x00", 2)
print("Local TCP advertisement parsing fixtures passed.")
