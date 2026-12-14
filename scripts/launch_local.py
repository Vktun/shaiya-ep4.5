#!/usr/bin/env python3
"""Preflight and foreground launch of the existing isolated login/roster probe."""
import argparse
from contextlib import closing
import json
import os
from pathlib import Path
import re
import sqlite3
import subprocess
import sys

if __package__:
    from .bind_test_account import private_store, verify_identity
    from .check_sql_contract import check
    from .preflight_ep45 import DATA_FILES
else:
    from bind_test_account import private_store, verify_identity
    from check_sql_contract import check
    from preflight_ep45 import DATA_FILES

ROOT = Path(__file__).resolve().parents[1]


def config(path):
    value = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(value, dict) or value.get("mode") not in ("login", "roster"):
        raise ValueError("Expected login or roster mode")
    keys = {"mode", "accounts"}
    keys |= {"map_ini", "database_id"} if value["mode"] == "roster" else {"login_port"}
    if set(value) != keys:
        raise ValueError("Unexpected or missing configuration fields")
    for key in ("accounts", "map_ini"):
        if key in value:
            if not isinstance(value[key], str) or not value[key]:
                raise ValueError("Invalid path")
            target = Path(value[key])
            value[key] = target if target.is_absolute() else path.absolute().parent / target
    key, maximum = ("database_id", 255) if value["mode"] == "roster" else ("login_port", 65535)
    if type(value[key]) is not int or not 1 <= value[key] <= maximum:
        raise ValueError("Invalid numeric launch option")
    return value


def runtime_environment(environ):
    # Freeze the exact settings used by SqlServerConfig::from_environment.
    # FreeTDS PORT + TDS_Version are the pinned reference's connection contract.
    result = dict(environ)
    defaults = {"DRIVER": "/usr/lib/x86_64-linux-gnu/odbc/libtdsodbc.so",
                "SERVER": "127.0.0.1", "PORT": "1433", "DATABASE": "PS_GameDefs"}
    for key, value in defaults.items():
        result.setdefault("ETERNITY_DB_" + key, value)
    if result["ETERNITY_DB_SERVER"] not in ("127.0.0.1", "localhost"):
        raise ValueError("Only isolated local SQL allowed")
    port = result["ETERNITY_DB_PORT"]
    if not re.fullmatch(r"[0-9]{1,5}", port) or not 1 <= int(port) <= 65535:
        raise ValueError("Invalid SQL port")
    if result["ETERNITY_DB_DATABASE"] != "PS_GameDefs":
        raise ValueError("Pinned definition catalog must be PS_GameDefs")
    if not all(result.get("ETERNITY_DB_" + key) for key in ("DRIVER", "USER", "PASSWORD")):
        raise ValueError("Missing runtime SQL credentials")
    return result


def connect_runtime(env):
    import pyodbc
    def attr(value):
        return "{" + value.replace("}", "}}") + "}"
    keys = ("DRIVER", "SERVER", "PORT", "UID", "PWD", "DATABASE")
    names = ("DRIVER", "SERVER", "PORT", "USER", "PASSWORD", "DATABASE")
    attributes = ";".join(key + "=" + attr(env["ETERNITY_DB_" + name])
                          for key, name in zip(keys, names))
    return pyodbc.connect(attributes + ";TDS_Version=7.4;ClientCharset=UTF-8;",
                          autocommit=True, timeout=10)


def enabled_identities(database):
    with closing(sqlite3.connect(database.as_uri() + "?mode=ro", uri=True)) as conn:
        rows = conn.execute("SELECT username,user_uid FROM accounts WHERE enabled=1 "
                            "ORDER BY user_uid LIMIT 1001").fetchall()
    if not 1 <= len(rows) <= 1000:
        raise ValueError("Expected 1 to 1000 enabled isolated test identities")
    return rows


def assets(value):
    path = value["map_ini"]
    if path.name != "Map.ini":
        raise ValueError("Expected original Map.ini")
    for name in DATA_FILES:
        candidate = path.parent / name
        if candidate.is_symlink() or not candidate.is_file() or not candidate.stat().st_size:
            raise ValueError("Missing, empty or linked server data: " + name)
    maps = path.parent / "Map"
    if maps.is_symlink() or not maps.is_dir():
        raise ValueError("Missing real Map directory")
    if not any(p.is_file() and not p.is_symlink() and p.stat().st_size > 0
               for p in maps.glob("*.svmap")):
        raise ValueError("Missing nonempty map files")
    return path.resolve(strict=True)


def preflight(value, env, connect=connect_runtime):
    database = private_store(value["accounts"])
    identities = enabled_identities(database)
    map_ini = assets(value) if value["mode"] == "roster" else None
    with closing(connect(env)) as db:
        cursor = db.cursor()
        report = check(cursor, value["mode"])
        if report["errors"]:
            # Metadata names only, never connection strings or SQL user rows.
            for issue in report["errors"]:
                print(issue, file=sys.stderr)
            raise ValueError("SQL metadata preflight failed")
        for username, uid in identities:
            verify_identity(cursor, username, uid)
    return database, map_ini, len(identities)


def command(value, database, map_ini, executable):
    if value["mode"] == "login":
        return [str(executable), "--isolated-test", str(database), str(value["login_port"])]
    return [str(executable), "--isolated-roster", str(database), str(map_ini),
            str(value["database_id"])]


def executable(path):
    if not path.is_file() or not os.access(path, os.X_OK):
        raise ValueError("Missing authorized build executable: " + path.name)
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--isolated-test", action="store_true", required=True)
    parser.add_argument("--config", type=Path, required=True)
    parser.add_argument("--start", action="store_true", help="Replace this process with the foreground probe")
    parser.add_argument("--authorized-reference", action="store_true")
    args = parser.parse_args()
    if args.start and not args.authorized_reference:
        parser.error("Starting reference-linked binaries requires explicit authorization")
    try:
        value = config(args.config)
        env = runtime_environment(os.environ)
        database, map_ini, count = preflight(value, env)
        print(f"Preflight passed: {value['mode']}; {count} enabled test identities. "
              "Metadata and file checks only; no live world.", flush=True)
        if not args.start:
            return 0
        build = ROOT / "build/login-compat"
        probe = executable(build / "ep45-login-probe")
        if map_ini is not None:
            map_check = executable(build / "ep45-map-check")
            result = subprocess.run([str(map_check), str(map_ini)], env=env,
                                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
            if result.returncode != 0:
                raise ValueError("Map template check failed")
        # No child supervisor, PID guessing or forced termination. SIGINT and
        # SIGTERM go directly to the probe's existing transport drain handler.
        argv = command(value, database, map_ini, probe)
        print("Starting isolated foreground probe; gameplay unavailable.", flush=True)
        os.execve(str(probe), argv, env)
    except Exception as error:
        # Driver errors may contain credentials; do not print exception text.
        print("Launch blocked or unavailable (" + type(error).__name__ + ")", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
