#!/usr/bin/env python3
"""Local evidence extraction only; no binary redistribution or gameplay execution."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
REFERENCE = ROOT / "references/core/Eternity"
PIN = "9388749c5ceade45b2bf53ed12ec21dd8ad56579"
EXPECTED = "0fb7c9f13b5bcf186118f8bfe73ab214226b93e8aa502b8e6fded4a8312bc547"
# Addresses and byte lengths from pinned research/coverage/ps_game.tsv.
FUNCTIONS = (
    ("PacketMaininterface", 0x00468420, 6348),
    ("EnableEquipment", 0x0045B450, 540),
    ("ItemBagToBag", 0x0045B690, 2205),
    ("ItemEquipmentAdd", 0x00454C70, 1864),
    ("ItemEquipmentRem", 0x004553C0, 2356),
    ("ItemEquipmentOptionAdd", 0x00455D00, 280),
    ("ItemEquipmentOptionRem", 0x00455E20, 348),
    ("IsWeapon", 0x0045B180, 25),
    ("IsOneHandWeapon", 0x0045B1A0, 35),
    ("IsShield", 0x0045B1D0, 14),
    ("isEquipSex", 0x0045B200, 33),
)


def capture(output: Path, executable: Path, objdump: str) -> None:
    output = output.resolve()
    local = (ROOT / ".local").resolve()
    if output == local or local not in output.parents or output.exists():
        raise ValueError("Choose a new directory below .local")
    actual = hashlib.sha256(executable.read_bytes()).hexdigest()
    if actual != EXPECTED:
        raise ValueError("Original ps_game.exe SHA-256 mismatch")
    revision = subprocess.check_output(
        ["git", "-C", str(REFERENCE), "rev-parse", "HEAD"], text=True
    ).strip()
    if revision != PIN:
        raise ValueError("Reference checkout does not match pinned commit")
    version = subprocess.check_output([objdump, "--version"], text=True).splitlines()[0]
    # Stage output in memory before publishing. Reject a wrong VA mapping or
    # an empty/disassembler-error result instead of writing false evidence.
    import re
    captures = []
    for name, start, length in FUNCTIONS:
        body = subprocess.check_output(
            [objdump, "-d", "-M", "intel", f"--start-address={start:#x}",
             f"--stop-address={start + length:#x}", str(executable)],
            text=True,
        )
        addresses = [
            int(match.group(1), 16)
            for line in body.splitlines()
            if (match := re.match(r"^\s*([0-9a-fA-F]+):\s+[0-9a-fA-F]{2}\s", line))
        ]
        if not addresses or addresses[0] != start or any(
            not start <= value < start + length for value in addresses
        ):
            raise ValueError(f"Unexpected instruction address range: {name}")
        data = body.encode("utf-8")
        captures.append((name, start, length, data, len(addresses)))
    output.mkdir(parents=True, exist_ok=False)
    entries = []
    for name, start, length, data, lines in captures:
        filename = name + ".asm.txt"
        (output / filename).write_bytes(data)
        entries.append({
            "function": name, "start_va": f"{start:08x}",
            "length": length, "file": filename, "instruction_lines": lines,
            "sha256": hashlib.sha256(data).hexdigest(),
        })
    manifest = {
        "reference_commit": PIN, "ps_game_sha256": actual,
        "objdump_version": version, "functions": entries,
        "scope": "Static disassembly only; no execution or semantic oracle",
    }
    (output / "manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--authorized-reference", action="store_true",
                        help="Assert permission to inspect this exact reference")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--objdump", default="objdump")
    args = parser.parse_args(argv)
    if not args.authorized_reference:
        parser.error("Explicit --authorized-reference is required")
    try:
        capture(args.output, REFERENCE / "originals/ps_game/ps_game.exe", args.objdump)
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        print(f"Evidence not captured: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
