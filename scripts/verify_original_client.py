#!/usr/bin/env python3
"""Read-only original client PE32 and archive fingerprint inspection; never runs Game.exe."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import stat
import struct
import subprocess
import sys

REQUIRED = ("game.exe", "data.sah", "data.saf")
SCHEMA = "ep45-client-fingerprints-v1"


def plain_path(path, directory=False):
    st = path.lstat()
    if stat.S_ISLNK(st.st_mode) or getattr(st, "st_file_attributes", 0) & 0x400:
        raise ValueError("Symbolic link or reparse point not accepted: " + path.name)
    if not (stat.S_ISDIR(st.st_mode) if directory else stat.S_ISREG(st.st_mode)):
        raise ValueError("Unexpected file type: " + path.name)
    return st


def read_at(stream, offset, count, length):
    if offset < 0 or count < 0 or offset > length or count > length - offset:
        raise ValueError("PE structure outside file")
    stream.seek(offset)
    data = stream.read(count)
    if len(data) != count:
        raise ValueError("Truncated PE structure")
    return data


def inspect_pe(path):
    length = plain_path(path).st_size
    with path.open("rb") as stream:
        dos = read_at(stream, 0, 64, length)
        if dos[:2] != b"MZ":
            raise ValueError("Game.exe has no DOS MZ header")
        pe = struct.unpack_from("<I", dos, 60)[0]
        if pe < 64 or pe > 1024 * 1024:
            raise ValueError("Unsupported PE header offset")
        header = read_at(stream, pe, 24, length)
        if header[:4] != b"PE\0\0":
            raise ValueError("Game.exe has no PE signature")
        machine, sections, timestamp, _, _, optional_size, flags = struct.unpack_from("<HHIIIHH", header, 4)
        if machine != 0x14c or not (flags & 2) or flags & 0x2000:
            raise ValueError("Game.exe must be an x86 executable, not a DLL")
        if not 1 <= sections <= 96 or not 96 <= optional_size <= 4096:
            raise ValueError("Unsupported PE header size")
        optional = read_at(stream, pe + 24, optional_size, length)
        if struct.unpack_from("<H", optional)[0] != 0x10b:
            raise ValueError("Expected PE32 optional header")
        entry = struct.unpack_from("<I", optional, 16)[0]
        image_size, headers_size = struct.unpack_from("<II", optional, 56)
        subsystem = struct.unpack_from("<H", optional, 68)[0]
        table_offset = pe + 24 + optional_size
        table = read_at(stream, table_offset, sections * 40, length)
        if not entry or entry >= image_size or headers_size < table_offset + len(table) or headers_size > length:
            raise ValueError("Invalid PE image or entry point")
        executable_entry = False
        for i in range(sections):
            sec = table[i * 40:(i + 1) * 40]
            virtual_size, address, raw_size, raw_offset = struct.unpack_from("<IIII", sec, 8)
            characteristics = struct.unpack_from("<I", sec, 36)[0]
            if raw_size and (raw_offset < headers_size or raw_offset > length or raw_size > length - raw_offset):
                raise ValueError("PE section raw data outside file")
            extent = max(virtual_size, raw_size)
            if extent and (address >= image_size or extent > image_size - address):
                raise ValueError("PE section outside image")
            if characteristics & 0x20000000 and address <= entry < address + min(extent, raw_size):
                executable_entry = True
        if not executable_entry:
            raise ValueError("PE entry point not in file-backed executable section")
        return {"machine": "i386", "format": "PE32", "sections": sections,
                "entry_rva": entry, "coff_timestamp": timestamp, "subsystem": subsystem}


def fingerprint(path):
    before = plain_path(path)
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        opened = stream.fileno()
        import os
        first = os.fstat(opened)
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
        last = os.fstat(opened)
    after = plain_path(path)
    def identity(s):
        return s.st_dev, s.st_ino, s.st_size, s.st_mtime_ns
    if not identity(before) == identity(first) == identity(last) == identity(after):
        raise ValueError("File changed during fingerprint: " + path.name)
    if not after.st_size:
        raise ValueError("Empty client file: " + path.name)
    return {"name": path.name, "bytes": after.st_size, "sha256": digest.hexdigest()}


def read_manifest(path):
    if plain_path(path).st_size > 65536:
        raise ValueError("Expected fingerprint manifest too large")
    def unique(pairs):
        result = {}
        for k, v in pairs:
            if k in result:
                raise ValueError("Duplicate manifest key")
            result[k] = v
        return result
    obj = json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique)
    if not isinstance(obj, dict) or set(obj) != {"schema", "sha256"} or obj["schema"] != SCHEMA:
        raise ValueError("Invalid fingerprint manifest schema")
    hashes = obj["sha256"]
    if not isinstance(hashes, dict) or set(hashes) != set(REQUIRED):
        raise ValueError("Expected manifest must fingerprint exactly Game.exe, data.sah and data.saf")
    if any(not isinstance(v, str) or not re.fullmatch(r"[0-9a-f]{64}", v) for v in hashes.values()):
        raise ValueError("Expected lowercase SHA256 values")
    return hashes


def inspect(root, expected=None, assets_tool=None):
    report = {"status": "inspection_failed", "files": {}, "pe": None,
              "fingerprints": "not_compared", "archive_index": "not_checked",
              "errors": [], "not_verified": ["rights and provenance", "EP4.5 version identity",
                  "full client integrity and content", "actual login, gameplay and persistence"]}
    try:
        plain_path(root, directory=True)
        names = {}
        for path in root.iterdir():
            key = path.name.casefold()
            if key in REQUIRED:
                if key in names:
                    raise ValueError("Ambiguous client filename: " + key)
                plain_path(path)
                names[key] = path
        if set(names) != set(REQUIRED):
            raise ValueError("Missing required client files: " + ", ".join(sorted(set(REQUIRED) - set(names))))
        report["pe"] = inspect_pe(names["game.exe"])
        for key in REQUIRED:
            report["files"][key] = fingerprint(names[key])
        report["observed_manifest"] = {"schema": SCHEMA, "sha256": {
            k: report["files"][k]["sha256"] for k in REQUIRED}}
        if expected is not None:
            reference = read_manifest(expected)
            differences = [k for k in REQUIRED if reference[k] != report["files"][k]["sha256"]]
            report["fingerprints"] = "mismatch" if differences else "matches_supplied_manifest"
            if differences:
                raise ValueError("Fingerprint mismatch: " + ", ".join(differences))
        with names["data.sah"].open("rb") as stream:
            report["sah_signature_hex"] = stream.read(3).hex()
        if assets_tool is not None:
            plain_path(assets_tool)
            # Only an explicitly supplied, locally built diagnostic executable.
            # Never execute Game.exe or a tool inside the original client folder.
            tool = assets_tool.resolve(strict=True)
            if tool.name.casefold() not in ("ep45-client-assets", "ep45-client-assets.exe"):
                raise ValueError("Expected locally built ep45-client-assets tool")
            if tool.is_relative_to(root.resolve(strict=True)):
                raise ValueError("Diagnostic executable must be outside original client directory")
            result = subprocess.run([str(tool), str(names["data.sah"].resolve()),
                                     str(names["data.saf"].resolve()), "list"],
                                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                    timeout=120, check=False)
            if result.returncode != 0:
                report["archive_index"] = "rejected_by_diagnostic"
                raise ValueError("SAH/SAF index rejected by independent reader; inspect format separately")
            report["archive_index"] = "reader_accepted_only"
        report["status"] = "inspection_passed_only"
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        report["errors"].append(str(exc))
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, required=True)
    parser.add_argument("--expected-manifest", type=Path, help="Independent trusted fingerprint baseline")
    parser.add_argument("--assets-tool", type=Path, help="Explicit locally built ep45-client-assets executable")
    args = parser.parse_args()
    report = inspect(args.client, args.expected_manifest, args.assets_tool)
    print(json.dumps(report, ensure_ascii=False, indent=2))
    return 0 if report["status"] == "inspection_passed_only" else 1


if __name__ == "__main__":
    sys.exit(main())
