#!/usr/bin/env python3
"""Export a scoped world ID catalog from local Map.ini and SQL definitions."""
import argparse
import configparser
from contextlib import closing
import json
import os
from pathlib import Path
import re
import sys

if __package__:
    from .launch_local import connect_runtime, runtime_environment
    from .check_sql_contract import inspect
else:
    from launch_local import connect_runtime, runtime_environment
    from check_sql_contract import inspect


def map_catalog(path):
    # Strict diagnostic subset: BASE/MapCount and SET_ZONE_n/MapName.
    # No attempt to emulate all Win32 profile parsing rules.
    if path.name != "Map.ini" or path.is_symlink() or not path.is_file():
        raise ValueError("Expected local Map.ini")
    if path.stat().st_size > 8 * 1024 * 1024:
        raise ValueError("Map.ini exceeds catalog budget")
    ini = configparser.ConfigParser(interpolation=None, strict=True)
    ini.read_string(path.read_bytes().decode("latin-1"))
    sections = {}
    for name in ini.sections():
        key = name.casefold()
        if key in sections:
            raise ValueError("Duplicate case-insensitive INI section")
        sections[key] = ini[name]
    if ini.defaults():
        raise ValueError("INI DEFAULT section not supported by catalog")
    raw = sections["base"].get("mapcount", "")
    if not re.fullmatch(r"[0-9]{1,5}", raw) or not 1 <= int(raw) <= 512:
        raise ValueError("MapCount outside supported catalog scope")
    directory = path.parent / "Map"
    if directory.is_symlink() or not directory.is_dir():
        raise ValueError("Missing local map directory")
    maps = []
    for mid in range(int(raw)):
        section = sections.get(f"set_zone_{mid}", {})
        filename = section.get("mapname", "").strip() or f"{mid}.svmap"
        if not re.fullmatch(r"[A-Za-z0-9_.-]+\.svmap", filename):
            raise ValueError("Unsupported map filename")
        target = directory / filename
        if target.is_symlink() or not target.is_file() or target.stat().st_size == 0:
            raise ValueError("Missing, linked or empty configured map")
        maps.append({"id": mid, "file": filename})
    return maps


def mob_catalog(cursor):
    tables, _ = inspect(cursor, "PS_GameDefs")
    if "MobID" not in tables.get("Mobs", set()):
        raise ValueError("PS_GameDefs.dbo.Mobs.MobID missing or not visible")
    # Fixed SELECT only; never invoke unknown stored procedure bodies.
    cursor.execute("SELECT TOP (100001) [MobID] FROM [PS_GameDefs].[dbo].[Mobs] ORDER BY [MobID]")
    rows = cursor.fetchmany(100001)
    if not 1 <= len(rows) <= 100000:
        raise ValueError("Mob catalog count outside budget")
    ids = [row[0] for row in rows]
    if any(type(mid) is not int or not 0 <= mid <= 0xffffffff for mid in ids):
        raise ValueError("Unexpected MobID type or range")
    if len(set(ids)) != len(ids):
        raise ValueError("Duplicate MobID")
    return sorted(ids)


def collect(map_ini, env, connect=connect_runtime):
    maps = map_catalog(map_ini)
    with closing(connect(env)) as db:
        mobs = mob_catalog(db.cursor())
    return {"mobIds": mobs, "mapIds": [m["id"] for m in maps], "maps": maps,
            "sources": {"mobIds": "PS_GameDefs.dbo.Mobs.MobID",
                        "mapIds": "Map.ini BASE/MapCount and SET_ZONE_n/MapName"},
            "nativeBehaviorVerified": False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--isolated-test", action="store_true", required=True)
    parser.add_argument("--map-ini", type=Path, required=True)
    args = parser.parse_args()
    try:
        report = collect(args.map_ini, runtime_environment(os.environ))
        print(json.dumps(report, indent=2))
        return 0
    except Exception as error:
        # SQL driver exceptions may contain credentials.
        print("Catalog export blocked (" + type(error).__name__ + ")", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
