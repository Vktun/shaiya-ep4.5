"""Read-only diagnostic comparison of Parsec Monster.SData and MON outputs."""
import argparse
import json
import pathlib
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe", type=pathlib.Path)
    parser.add_argument("monster", type=pathlib.Path)
    parser.add_argument("mon", type=pathlib.Path)
    parser.add_argument("--index-base", type=int, choices=(0, 1), required=True)
    args = parser.parse_args()

    def read(kind, path):
        result = subprocess.run(
            ["dotnet", str(args.probe.resolve(strict=True)), kind, str(path.resolve(strict=True))],
            capture_output=True, timeout=30, check=True)
        return json.loads(result.stdout)["records"]

    try:
        monsters = read("monster", args.monster)
        models = read("mon", args.mon)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        print(f"Resource probe failed: {error}", file=sys.stderr)
        return 2

    unresolved = []
    resolved = 0
    for mob in monsters:
        index = mob["modelId"] - args.index_base
        if 0 <= index < len(models):
            resolved += 1
        else:
            unresolved.append({"row": mob["index"], "modelId": mob["modelId"],
                               "candidateIndex": index})
    print(json.dumps({"indexBase": args.index_base, "mappingVerified": False,
                      "monsterRows": len(monsters), "modelRows": len(models),
                      "resolved": resolved, "unresolved": unresolved}))
    return 1 if unresolved else 0


if __name__ == "__main__":
    sys.exit(main())
