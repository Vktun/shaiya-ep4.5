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
    if value['mode'] == 'roster' and 'resource_audit' in value:
        keys.add('resource_audit')
        value['resource_audit'] = audit_config(value['resource_audit'], path.absolute().parent)
    if value["mode"] == "roster" and "world_resources" in value:
        keys.add("world_resources")
        value["world_resources"] = world_resource_config(value["world_resources"])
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


# Ordered positional contract of ep45-world-resource-check. Explicit values
# only: mob allocation maxima are not row counts, and seeds are not defaults.
WORLD_RESOURCE_FIELDS = (
    ("mob_max_id", 1, 65535),
    ("mob_skill_max_id", 1, 65535),
    ("item_server_id", 1, 255),
    ("item_start_id", 0, 0xffffffff),
    ("item_object_serial", 0, 0xffffffff),
    ("random_seed", 0, 0xffffffff),
)


def world_resource_config(value):
    if not isinstance(value, dict) or set(value) != {key for key, _, _ in WORLD_RESOURCE_FIELDS}:
        raise ValueError("Expected explicit original world resource allocation values")
    for key, lower, upper in WORLD_RESOURCE_FIELDS:
        if type(value[key]) is not int or not lower <= value[key] <= upper:
            raise ValueError("Invalid world resource option: " + key)
    return dict(value)


def run_world_resource_check(value, map_ini, env, runner=subprocess.run, *, authorized_reference=False):
    options = value.get("world_resources")
    if options is None:
        return False
    if not authorized_reference:
        raise ValueError("World resource check requires explicit authorization")
    if value.get("mode") != "roster" or map_ini is None:
        raise ValueError("World resource check requires roster resources")
    options = world_resource_config(options)
    sequence = map_ini.parent / "SequenceItemCreate.ini"
    if sequence.is_symlink() or not sequence.is_file() or not sequence.stat().st_size:
        raise ValueError("Missing, empty or linked SequenceItemCreate.ini")
    # Freeze and revalidate the exact local SQL configuration. Credentials
    # remain in the child's environment, not command arguments or output.
    env = runtime_environment(env)
    checker = executable(ROOT / "build/login-compat/ep45-world-resource-check")
    argv = [str(checker), "--authorized-reference", str(map_ini)]
    argv.extend(str(options[key]) for key, _, _ in WORLD_RESOURCE_FIELDS)
    result = runner(argv, env=env, stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL, timeout=300)
    if result.returncode != 0:
        raise ValueError("Authorized world resource load failed")
    print("World resource load passed; no live WorldRoot or gameplay verified.", flush=True)
    return True


def audit_config(value, base):
    if not isinstance(value, dict):
        raise ValueError("Invalid resource audit configuration")
    source = value.get("map_source", "parsec")
    if source not in ("parsec", "reference"):
        raise ValueError("Unknown audit map source")
    required = {"policy", "probe", "items", "catalog"}
    if source == "parsec":
        required.add("maps")
    if set(value) != required | ({"map_source"} if "map_source" in value else set()):
        raise ValueError("Invalid resource audit configuration")
    if value["policy"] not in ("report", "require"):
        raise ValueError("Invalid resource audit policy")
    result = dict(value)
    for key in ("probe", "items", "catalog"):
        raw = value[key]
        if not isinstance(raw, str) or not raw:
            raise ValueError("Invalid audit path")
        path = Path(raw)
        result[key] = path if path.is_absolute() else base / path
    result["map_source"] = source
    if source == "reference":
        return result
    maps = value["maps"]
    if not isinstance(maps, list) or not 1 <= len(maps) <= 512:
        raise ValueError("Expected 1 to 512 explicit map mappings")
    ids = set()
    for mapping in maps:
        if not isinstance(mapping, dict) or set(mapping) != {"id", "file"}:
            raise ValueError("Invalid map mapping")
        mid, name = mapping["id"], mapping["file"]
        if type(mid) is not int or not 0 <= mid <= 0xffffffff or mid in ids:
            raise ValueError("Invalid or duplicate map ID")
        if not isinstance(name, str) or not re.fullmatch(r"[A-Za-z0-9_.-]+\.svmap", name):
            raise ValueError("Invalid map filename")
        ids.add(mid)
    return result


def run_resource_audit(value, map_ini, runner=subprocess.run, *, authorized_reference=False):
    options = value.get("resource_audit")
    if options is None:
        return None
    source = options.get("map_source", "parsec")
    directory = map_ini.parent / "Map"
    if source == "reference" and not authorized_reference:
        raise ValueError("Reference map audit requires explicit authorization")
    if source == "parsec":
        present = {p.name for p in directory.glob("*.svmap")}
        mapped = {m["file"] for m in options["maps"]}
        if mapped != present:
            raise ValueError("Explicit audit mapping must cover every local svmap")
    def regular(path):
        if path.is_symlink() or not path.is_file() or path.stat().st_size == 0:
            raise ValueError("Missing, empty or linked audit input")
        return str(path.resolve(strict=True))
    argv = [sys.executable, str(ROOT / "tools/parsec-probe/audit_world.py"),
            regular(options["probe"]), "--items", regular(options["items"]),
            "--npcquest", regular(map_ini.parent / "NpcQuest.SData"),
            "--catalog", regular(options["catalog"])]
    if source == "reference":
        checker = executable(ROOT / "build/login-compat/ep45-map-check")
        argv.extend(["--reference-map-check", regular(checker), "--map-ini",
                     regular(map_ini), "--authorized-reference"])
    else:
        for mapping in options["maps"]:
            argv.extend(["--map", str(mapping["id"]), regular(directory / mapping["file"])])
    # Do not pass SQL credentials to this independent resource tool.
    env = {k: v for k, v in os.environ.items() if not k.startswith(("ETERNITY_DB_", "EP45_AUDIT_"))}
    result = runner(argv, env=env, capture_output=True, text=True, timeout=300)
    if result.returncode not in (0, 1):
        raise ValueError("Resource audit could not complete")
    report = json.loads(result.stdout)
    if (not isinstance(report, dict) or report.get("nativeBehaviorVerified") is not False
            or report.get("mapSource") != ("authorized-reference" if source == "reference" else "parsec-diagnostic")
            or not isinstance(report.get("issues"), list)
            or bool(report["issues"]) != (result.returncode == 1)):
        raise ValueError("Invalid resource audit result")
    findings = len(report["issues"])
    print(f"Resource audit: {findings} findings; policy={options['policy']}; diagnostic only.", flush=True)
    if findings and options["policy"] == "require":
        raise ValueError("Resource audit findings block opted-in launch")
    return findings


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


def preflight(value, env, connect=connect_runtime, *, authorized_reference=False):
    if "world_resources" in value and not authorized_reference:
        raise ValueError("World resource check requires explicit authorization")
    database = private_store(value["accounts"])
    identities = enabled_identities(database)
    map_ini = assets(value) if value["mode"] == "roster" else None
    if map_ini is not None:
        run_resource_audit(value, map_ini, authorized_reference=authorized_reference)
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
    if map_ini is not None:
        run_world_resource_check(value, map_ini, env, authorized_reference=authorized_reference)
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
        database, map_ini, count = preflight(value, env, authorized_reference=args.authorized_reference)
        print(f"Preflight passed: {value['mode']}; {count} enabled test identities. "
              "No live world or gameplay verified.", flush=True)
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
