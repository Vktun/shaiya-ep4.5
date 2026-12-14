#!/usr/bin/env python3
"""Bind an existing authorized local SQL test identity to the independent account store."""
import argparse
import getpass
import json
import os
from pathlib import Path
import re
import sqlite3
import stat
import subprocess
import sys

MAX_UID = 2147483647
IDENTITY_QUERY = (
    "SELECT UserUID, UserID FROM PS_UserData.dbo.Users_Master "
    "WHERE UserUID=? OR UserID=?"
)


def validate_identity(username, uid):
    if (not isinstance(username, str) or not re.fullmatch(r"[!-~]{1,12}", username)
            or type(uid) is not int or not 1 <= uid <= MAX_UID):
        raise ValueError("Invalid test identity")


def verify_identity(cursor, username, uid):
    validate_identity(username, uid)
    cursor.execute(IDENTITY_QUERY, uid, username)
    # Detect UID ambiguity and SQL collation collisions, including names that
    # differ only by case or trailing spaces. Never normalize the wire name.
    rows = cursor.fetchmany(2)
    if len(rows) != 1 or len(rows[0]) != 2:
        raise ValueError("SQL identity missing or ambiguous")
    if type(rows[0][0]) is not int or rows[0][0] != uid or rows[0][1] != username:
        raise ValueError("SQL identity mismatch")


def load_manifest(path):
    records = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(records, list) or not 1 <= len(records) <= 100:
        raise ValueError("Manifest must contain 1 to 100 test identities")
    names, ids = set(), set()
    for row in records:
        if not isinstance(row, dict) or set(row) != {"username", "uid"}:
            raise ValueError("Only username and uid are allowed in manifest")
        validate_identity(row["username"], row["uid"])
        if row["username"].casefold() in names or row["uid"] in ids:
            raise ValueError("Duplicate or case-conflicting manifest identity")
        names.add(row["username"].casefold())
        ids.add(row["uid"])
    return records


def private_store(path):
    # Restrict this tool to a preinitialized private store in a trusted
    # service-owned directory. The operator must stop concurrent writers.
    info = path.lstat()
    parent = path.parent.lstat()
    if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.geteuid()
            or stat.S_IMODE(info.st_mode) != 0o600 or info.st_nlink != 1
            or not stat.S_ISDIR(parent.st_mode) or parent.st_uid != os.geteuid()
            or stat.S_IMODE(parent.st_mode) & 0o077):
        raise ValueError("Credential database or directory is not private")
    return path.resolve(strict=True)


def local_available(database, username, uid):
    # Read-only. Detect conflicting local identities before asking for a
    # password; the actual CLI also enforces the database UNIQUE constraints.
    with sqlite3.connect(database.as_uri() + "?mode=ro", uri=True) as conn:
        rows = conn.execute(
            "SELECT username,user_uid FROM accounts WHERE user_uid=? OR username=? COLLATE NOCASE",
            (uid, username),
        ).fetchmany(2)
    if rows:
        raise ValueError("Local credential identity already exists or conflicts")


def plan(cursor, database, records):
    # No credentials in the manifest; no local or SQL writes during planning.
    results = []
    for row in records:
        username, uid = row["username"], row["uid"]
        try:
            verify_identity(cursor, username, uid)
            local_available(database, username, uid)
        except Exception:
            results.append({"uid": uid, "status": "blocked"})
        else:
            results.append({"uid": uid, "status": "ready_to_bind"})
    return results


def bind(cursor, database, executable, username, uid, read_password=getpass.getpass):
    verify_identity(cursor, username, uid)
    local_available(database, username, uid)
    if not sys.stdin.isatty() and read_password is getpass.getpass:
        raise ValueError("Interactive terminal required for password entry")
    password = read_password("New test password: ")
    confirm = read_password("Repeat test password: ")
    if password != confirm or not re.fullmatch(r"[!-~]{8,12}", password):
        raise ValueError("Password mismatch or outside 8-12 printable ASCII")
    # Recheck after the interactive prompt. This is not a distributed
    # transaction; the login gate must still verify identity at every login.
    verify_identity(cursor, username, uid)
    local_available(database, username, uid)
    result = subprocess.run(
        [str(executable), str(database), "create", username, str(uid)],
        input=password + "\n", text=True, capture_output=True, timeout=30,
    )
    if result.returncode != 0:
        raise RuntimeError("Credential CLI failed; inspect local store state")
    # Do not emit subprocess output: even errors could include sensitive data.


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--isolated-test", action="store_true", required=True)
    parser.add_argument("--accounts", type=Path, required=True)
    sub = parser.add_subparsers(dest="action", required=True)
    check = sub.add_parser("plan")
    check.add_argument("--manifest", type=Path, required=True)
    create = sub.add_parser("bind")
    create.add_argument("--username", required=True)
    create.add_argument("--uid", type=int, required=True)
    create.add_argument("--account-cli", type=Path, required=True)
    args = parser.parse_args()
    try:
        from verify_character_persistence import connect
        database = private_store(args.accounts)
        sql = connect(database="master")
        try:
            if args.action == "plan":
                result = plan(sql.cursor(), database, load_manifest(args.manifest))
                print(json.dumps(result, indent=2))
                return 1 if any(row["status"] == "blocked" for row in result) else 0
            exe = args.account_cli.resolve(strict=True)
            if not exe.is_file() or not os.access(exe, os.X_OK):
                raise ValueError("Trusted account executable required")
            bind(sql.cursor(), database, exe, args.username, args.uid)
            print("Local credential created for verified test UID; SQL unchanged")
            return 0
        finally:
            sql.close()
    except Exception as error:
        print("Account binding blocked or unavailable (" + type(error).__name__ + ")",
              file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
