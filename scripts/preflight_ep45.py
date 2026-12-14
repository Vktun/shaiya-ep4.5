#!/usr/bin/env python3
"""Read-only inventory of locally supplied EP4.5 files. Not a version or SQL integrity check."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

DATABASES = ("PS_GameDefs", "PS_GameData", "PS_UserData")
DATA_FILES = ("Map.ini", "NpcQuest.SData", "Obelisk.ini", "ItemEnchant.ini", "KillStatus.SData", "GuildHouse.ini")

def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()

def inventory(root, label, errors, hashes):
    result = {}
    if not root.is_dir() or root.is_symlink():
        errors.append(label + ": expected a real directory")
        return result
    for path in sorted(root.rglob("*")):
        relative = path.relative_to(root).as_posix()
        if path.is_symlink():
            errors.append(label + ": symbolic link: " + relative)
            continue
        if not path.is_file():
            continue
        try:
            size = path.stat().st_size
            entry = {"path": relative, "bytes": size}
            if hashes:
                entry["sha256"] = digest(path)
            result[relative] = entry
        except OSError:
            errors.append(label + ": unreadable file: " + relative)
    return result

def check(backups, data, client, hashes=False):
    errors, warnings = [], []
    groups = {name: inventory(root, name, errors, hashes)
              for name, root in (("backups", backups), ("server_data", data), ("client", client))}
    def require(group, name):
        files = groups[group]
        if name in files and files[name]["bytes"] > 0:
            return
        matches = [p for p in files if p.casefold() == name.casefold() and files[p]["bytes"] > 0]
        errors.append(group + ": missing or empty exact file " + name +
                      (" (case differs: " + ", ".join(matches) + ")" if matches else ""))
    for name in DATABASES:
        require("backups", name)
    candidates = [p for p in groups["backups"] if re.fullmatch(r"(?:PS|OMG)_[A-Za-z0-9_]+", p)]
    for path in groups["backups"]:
        if re.fullmatch(r"(?:PS|OMG)_[A-Za-z0-9_]+\.bak", path, re.IGNORECASE):
            warnings.append("Backup extension not accepted by pinned upstream restore tool: " + path)
    for name in DATA_FILES:
        require("server_data", name)
    maps = [p for p, entry in groups["server_data"].items()
            if re.fullmatch(r"Map/[^/]+\.svmap", p) and entry["bytes"] > 0]
    if not maps:
        errors.append("server_data: expected non-empty Map/*.svmap files")
    executables = [p for p, entry in groups["client"].items()
                   if "/" not in p and p.casefold() == "game.exe" and entry["bytes"] > 0]
    if len(executables) != 1:
        errors.append("client: expected exactly one non-empty Game.exe in client root")
    return {"status": "layout_failed" if errors else "layout_passed_only",
            "hashes_included": hashes, "errors": errors, "warnings": warnings,
            "backup_candidates": candidates, "map_count": len(maps),
            "files": {k: list(v.values()) for k, v in groups.items()},
            "not_verified": ["EP4.5 version and rights", "SQL backup integrity and schema",
                             "map completeness and binary formats", "client/server compatibility",
                             "login and actual gameplay"]}

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--backups", type=Path, required=True)
    parser.add_argument("--server-data", type=Path, required=True)
    parser.add_argument("--client", type=Path, required=True)
    parser.add_argument("--sha256", action="store_true", help="Hash every regular file; may be slow.")
    args = parser.parse_args()
    report = check(args.backups, args.server_data, args.client, args.sha256)
    print(json.dumps(report, ensure_ascii=False, indent=2))
    return 1 if report["errors"] else 0

if __name__ == "__main__":
    sys.exit(main())
