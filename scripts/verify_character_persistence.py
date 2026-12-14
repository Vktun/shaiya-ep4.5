#!/usr/bin/env python3
"""Offline SELECT-only evidence for an isolated save/relogin acceptance test."""
import argparse
import datetime
import decimal
import hashlib
import json
import math
import os
from pathlib import Path
import sys

VERSION = 1
CORE = ("Level", "StatPoint", "SkillPoint", "Str", "Dex", "Rec", "Int",
        "Wis", "Luc", "HP", "MP", "SP", "MapID", "Dir", "Exp", "Money",
        "PosX", "PosY", "PosZ")
# Fixed, verified table names. Account-owned collections cover all rows for
# the selected UID (including other server IDs); isolate the entire account.
TABLES = {
    "inventory": ("CharItems", "CharID"),
    "skills": ("CharSkills", "CharID"),
    "quests": ("CharQuests", "CharID"),
    "quick_slots": ("CharQuickSlots", "CharID"),
    "save_points": ("CharSavePoint", "CharID"),
    "bank": ("UserStoredItems", "UserUID"),
    "point_items": ("UserStoredPointItems", "UserUID"),
    "market": ("MarketCharConcern", "CharID"),
}


def canonical(value):
    if value is None or isinstance(value, (str, bool, int)):
        return value
    if isinstance(value, float):
        if not math.isfinite(value):
            raise ValueError("Non-finite database number")
        return str(decimal.Decimal(str(value)).normalize())
    if isinstance(value, decimal.Decimal):
        if not value.is_finite():
            raise ValueError("Non-finite database decimal")
        return str(value.normalize())
    if isinstance(value, (datetime.date, datetime.time, datetime.datetime)):
        return {"time": value.isoformat()}
    if isinstance(value, (bytes, bytearray, memoryview)):
        return {"hex": bytes(value).hex()}
    raise ValueError("Unsupported database value type")


def encode(value):
    return json.dumps(value, ensure_ascii=True, sort_keys=True, separators=(",", ":"),
                      allow_nan=False)


def collection(columns, rows):
    if not columns or len(set(columns)) != len(columns):
        raise ValueError("Missing or duplicate database columns")
    records = []
    for row in rows:
        if len(row) != len(columns):
            raise ValueError("Unexpected row width")
        records.append(encode(dict(zip(columns, map(canonical, row)))))
    records.sort()
    return {"count": len(records),
            "sha256": hashlib.sha256(encode(records).encode()).hexdigest()}


def capture(cursor, account, character, server):
    cursor.execute("SELECT " + ",".join("["+name+"]" for name in CORE) +
                   " FROM dbo.Chars WHERE UserUID=? AND CharID=? AND ServerID=? AND Del=0",
                   account, character, server)
    rows = cursor.fetchall()
    if len(rows) != 1 or len(rows[0]) != len(CORE):
        raise ValueError("Expected exactly one owned, nondeleted character")
    core = dict(zip(CORE, map(canonical, rows[0])))
    if any(value is None for value in core.values()):
        raise ValueError("Core contains NULL")
    groups = {}
    for group, (table, field) in TABLES.items():
        identity = character if field == "CharID" else account
        cursor.execute(f"SELECT * FROM dbo.[{table}] WHERE [{field}]=?", identity)
        groups[group] = collection([d[0] for d in cursor.description], cursor.fetchall())
    return {"version": VERSION, "identity": [account, character, server],
            "core": core, "groups": groups}


def number(value):
    if isinstance(value, bool) or not isinstance(value, (str, int, float)):
        raise ValueError("Expected numeric value")
    result = decimal.Decimal(str(value))
    if not result.is_finite():
        raise ValueError("Expected finite numeric value")
    return result


def matches(actual, expected, field):
    if isinstance(expected, dict):
        if field not in {"PosX", "PosY", "PosZ"} or set(expected) != {"value", "tolerance"}:
            raise ValueError("Tolerance allowed only for coordinates")
        tolerance = number(expected["tolerance"])
        if tolerance < 0 or tolerance > 0.01:
            raise ValueError("Coordinate tolerance must be within 0.01")
        return abs(number(actual)-number(expected["value"])) <= tolerance
    return number(actual) == number(expected)


def verify(before, after, relog, expected):
    for snap in (before, after, relog):
        if (snap.get("version") != VERSION or snap.get("identity") != before.get("identity")
                or set(snap.get("core", {})) != set(CORE)
                or set(snap.get("groups", {})) != set(TABLES)):
            raise ValueError("Incompatible snapshot identity/schema")
        for entry in snap["groups"].values():
            if (not isinstance(entry.get("count"), int) or entry["count"] < 0
                    or not isinstance(entry.get("sha256"), str)
                    or len(entry["sha256"]) != 64):
                raise ValueError("Invalid collection digest")
    if not isinstance(expected, dict) or set(expected) != {"core", "unchanged_groups"}:
        raise ValueError("Expected manifest requires core and unchanged_groups")
    target = expected["core"]
    unchanged = expected["unchanged_groups"]
    if not isinstance(target, dict) or not target or not set(target) <= set(CORE):
        raise ValueError("Specify at least one known expected core field")
    if not isinstance(unchanged, list) or not all(isinstance(x, str) and x in TABLES for x in unchanged):
        raise ValueError("Invalid unchanged groups")
    if not any(not matches(before["core"][k], v, k) for k,v in target.items()):
        raise ValueError("Expected mutation already matches baseline; no write evidence")
    problems = []
    for key, value in target.items():
        for stage, snap in (("after", after), ("relog", relog)):
            if not matches(snap["core"][key], value, key):
                problems.append(f"{stage}: expected core field {key} differs")
    # The relog test is quiescent, with no gameplay or state-changing action.
    # All audited core fields and collection hashes must agree after relog.
    for key in CORE:
        if number(after["core"][key]) != number(relog["core"][key]):
            problems.append(f"relog: core field {key} changed")
    for key in TABLES:
        if after["groups"][key] != relog["groups"][key]:
            problems.append(f"relog: group {key} changed")
    for key in unchanged:
        if before["groups"][key] != after["groups"][key]:
            problems.append(f"save: unchanged group {key} changed")
    return problems


def reserve(path, value):
    # No overwrite; file contains selected game data and must stay private.
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, "w", encoding="utf-8") as stream:
        json.dump(value, stream, indent=2, ensure_ascii=True, allow_nan=False)
        stream.write("\n")


def connect():
    import pyodbc
    def attr(value):
        return "{" + value.replace("}", "}}") + "}"
    host = os.environ.get("EP45_AUDIT_HOST", "127.0.0.1")
    if host not in ("127.0.0.1", "localhost"):
        raise ValueError("Only isolated local SQL Server allowed")
    port = int(os.environ.get("EP45_AUDIT_PORT", "1433"))
    if not 1 <= port <= 65535:
        raise ValueError("Invalid SQL port")
    driver = os.environ.get("EP45_AUDIT_DRIVER", "ODBC Driver 18 for SQL Server")
    user = os.environ["EP45_AUDIT_USER"]
    password = os.environ["EP45_AUDIT_PASSWORD"]
    return pyodbc.connect("DRIVER="+attr(driver)+";SERVER="+attr(f"{host},{port}")+
        ";DATABASE=PS_GameData;UID="+attr(user)+";PWD="+attr(password)+
        ";Encrypt=yes;TrustServerCertificate=yes;", autocommit=True, timeout=10)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    snap = sub.add_parser("capture")
    snap.add_argument("--isolated-quiescent-test", action="store_true", required=True)
    snap.add_argument("--account", type=int, required=True)
    snap.add_argument("--character", type=int, required=True)
    snap.add_argument("--server", type=int, default=1)
    snap.add_argument("--output", type=Path, required=True)
    check = sub.add_parser("verify")
    for field in ("before", "after", "relog", "expected"):
        check.add_argument("--"+field, type=Path, required=True)
    args = parser.parse_args()
    try:
        if args.command == "capture":
            if not (0<args.account<=2147483647 and 0<args.character<=2147483647 and 0<args.server<=255):
                raise ValueError("Invalid test identity")
            db = connect()
            try:
                snapshot = capture(db.cursor(), args.account,args.character,args.server)
            finally:
                db.close()
            reserve(args.output, snapshot)
            print("Captured SQL evidence; no save result inferred")
            return 0
        values = [json.loads(getattr(args, field).read_text(encoding="utf-8"))
                  for field in ("before", "after", "relog", "expected")]
        problems = verify(*values)
        for problem in problems:
            print(problem)
        if problems:
            return 1
        print("Selected persistence assertions passed; not proof of full transaction atomicity")
        return 0
    except Exception as error:
        # Never dump connection strings, raw SQL rows or credentials.
        print("Persistence evidence unavailable or invalid ("+type(error).__name__+")", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
