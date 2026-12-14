#!/usr/bin/env python3
"""Exercise the actual standalone account executable, without SQL Server."""
import pathlib
import secrets
import sqlite3
import stat
import subprocess
import sys
import tempfile


def run(exe, db, *args, password=None, code=0, output=None):
    result = subprocess.run(
        [str(exe), str(db), *args],
        input="" if password is None else password + "\n",
        text=True, capture_output=True, timeout=10,
    )
    if result.returncode != code:
        raise AssertionError(f"{args[0]}: expected exit {code}, got {result.returncode}")
    if output is not None and result.stdout.strip() != output:
        raise AssertionError(f"{args[0]}: incorrect result")
    if password is not None and password in (result.stdout + result.stderr):
        raise AssertionError("Password appeared in command output")


def main():
    exe = pathlib.Path(sys.argv[1]).resolve(strict=True)
    secret = secrets.token_hex(6)
    wrong = "!" + secret[1:]
    with tempfile.TemporaryDirectory(prefix="ep45-cli-") as folder:
        db = pathlib.Path(folder) / "accounts.sqlite"
        run(exe, db, "verify", "TestUser", password=secret, code=2)
        assert not db.exists(), "Verification created a credential database"
        run(exe, db, "init")
        assert stat.S_IMODE(db.stat().st_mode) == 0o600, "Credential database is not private"
        run(exe, db, "create", "TestUser", "42", password=secret)
        run(exe, db, "create", "OtherUser", "42", password=secret, code=2)
        run(exe, db, "create", "TestUser", "43", password=secret, code=2)
        run(exe, db, "init")
        run(exe, db, "verify", "TestUser", password=secret, output="Status=0 UserUID=42")
        run(exe, db, "verify", "TestUser", password=wrong, code=1, output="Status=-3 UserUID=0")
        run(exe, db, "verify", "Missing", password=secret, code=1, output="Status=-3 UserUID=0")
        run(exe, db, "disable", "TestUser")
        run(exe, db, "verify", "TestUser", password=secret, code=1, output="Status=-3 UserUID=0")
        run(exe, db, "enable", "TestUser")
        run(exe, db, "verify", "TestUser", password=secret, output="Status=0 UserUID=42")
        with sqlite3.connect(db) as connection:
            rows = connection.execute(
                "SELECT username,user_uid,length(salt),length(verifier),iterations,enabled FROM accounts"
            ).fetchall()
        assert rows == [("TestUser",42,16,32,600000,1)], "Credential row contract differs"
    print("Standalone account CLI smoke passed (SQLite only; no SQL Server or TCP).")


if __name__ == "__main__":
    main()
