"""Read-only, scoped world reference audit using the pinned Parsec probe."""
import argparse
import collections
import json
import pathlib
import subprocess
import sys


def audit(items, quests, maps, catalog):
    issues = []
    checked = collections.Counter()
    skipped = collections.Counter()

    def issue(kind, where, key):
        issues.append({"kind": kind, "where": where, "key": key})

    def unique(values, kind):
        result = set()
        for key in values:
            if key in result:
                issue("duplicate-" + kind, kind, key)
            result.add(key)
        return result

    def ref(kind, where, key, valid):
        checked[kind] += 1
        if key not in valid:
            issue("missing-" + kind, where, key)

    def optional(kind, where, key, valid):
        # Zero is treated as absent only for the explicitly optional fields.
        if key == 0 or key == (0, 0):
            skipped[kind] += 1
        else:
            ref(kind, where, key, valid)

    def ids(name):
        values = catalog[name]
        if not isinstance(values, list) or any(type(x) is not int or not 0 <= x <= 0xffffffff for x in values):
            raise ValueError("Invalid catalog " + name)
        if len(values) != len(set(values)):
            raise ValueError("Duplicate catalog " + name)
        return set(values)

    mob_ids, map_ids = ids("mobIds"), ids("mapIds")
    item_keys = unique(((r["itemType"], r["itemTypeId"]) for r in items["records"]), "item")
    quest_ids = unique((q["id"] for q in quests["quests"]), "quest")
    merchants = quests["merchants"]
    gates = quests["gatekeepers"]
    npcs = [r["npc"] for r in merchants + gates]
    npcs.extend(n for group in quests["standard"].values() for n in group)
    npc_keys = unique(((n["type"], n["typeId"]) for n in npcs), "npc")
    for n in npcs:
        where = f'npc:{n["type"]}:{n["typeId"]}'
        for qid in n["inQuestIds"] + n["outQuestIds"]:
            ref("quest", where, qid, quest_ids)
    for merchant in merchants:
        n = merchant["npc"]
        for r in merchant["items"]:
            ref("item", f'merchant:{n["type"]}:{n["typeId"]}',
                (r["itemType"], r["itemTypeId"]), item_keys)
    for gate in gates:
        n = gate["npc"]
        for idx, target in enumerate(gate["targets"]):
            # Map 0 may be a real map: never discard it implicitly.
            ref("map", f'gate:{n["type"]}:{n["typeId"]}:{idx}', target["mapId"], map_ids)
    for link in quests["itemLinks"]:
        index = link["index"]
        key = (index // 256, index % 256)
        ref("item", f"itemLink:{index}", key, item_keys)
        for qid in link["start"] + link["end"]:
            ref("quest", f"itemLink:{index}", qid, quest_ids)
    for q in quests["quests"]:
        where = f'quest:{q["id"]}'
        optional("quest", where + ":previous", q["previousQuestId"], quest_ids)
        for field in ("requiredItems", "farmItems"):
            for r in q[field]:
                if r["count"]:
                    ref("item", where + ":" + field, (r["type"], r["typeId"]), item_keys)
                else:
                    skipped["item"] += 1
        for i in (1, 2):
            if q[f"requiredMobCount{i}"]:
                ref("mob", where + f":kill{i}", q[f"requiredMobId{i}"], mob_ids)
            else:
                skipped["mob"] += 1
        for idx, r in enumerate(q["results"]):
            optional("item", where + f":reward{idx}", (r["itemType"], r["itemTypeId"]), item_keys)
            optional("quest", where + f":next{idx}", r["nextQuestId"], quest_ids)
    for map_id, m in maps:
        ref("map", f"inputMap:{map_id}", map_id, map_ids)
        for n in m["npcs"]:
            ref("npc", f"map:{map_id}:npc", (n["npcType"], n["npcId"]), npc_keys)
        for idx, area in enumerate(m["monsterAreas"]):
            for spawn in area["monsters"]:
                ref("mob", f"map:{map_id}:spawn:{idx}", spawn["mobId"], mob_ids)
        for idx, portal in enumerate(m["portals"]):
            ref("map", f"map:{map_id}:portal:{idx}", portal["targetMapId"], map_ids)
    return {"scope": "supplied catalogs and files only", "nativeBehaviorVerified": False,
            "checks": dict(sorted(checked.items())), "optionalSkipped": dict(sorted(skipped.items())),
            "issues": issues,
            "notChecked": ["quest start/end NPC semantics", "skill IDs", "player collision",
                           "Monster.SData row-to-MobID mapping", "native sentinel semantics"]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe", type=pathlib.Path)
    parser.add_argument("--items", required=True, type=pathlib.Path)
    parser.add_argument("--npcquest", required=True, type=pathlib.Path)
    parser.add_argument("--catalog", required=True, type=pathlib.Path)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--map", nargs=2, action="append", metavar=("ID", "PATH"))
    mode.add_argument("--reference-map-check", type=pathlib.Path)
    parser.add_argument("--map-ini", type=pathlib.Path)
    parser.add_argument("--authorized-reference", action="store_true")
    args = parser.parse_args()
    if args.reference_map_check and (not args.map_ini or not args.authorized_reference):
        parser.error('Reference map mode requires --map-ini and --authorized-reference')
    if args.map and (args.map_ini or args.authorized_reference):
        parser.error('Reference options require --reference-map-check')

    def read(kind, path):
        result = subprocess.run(
            ["dotnet", str(args.probe.resolve(strict=True)), kind, str(path.resolve(strict=True))],
            capture_output=True, timeout=30, check=True)
        value = json.loads(result.stdout)
        if value.get("episode") != "EP4" or value.get("roundTrip") is not True:
            raise ValueError("Probe did not return an EP4 round-trip result")
        return value

    try:
        catalog = json.loads(args.catalog.read_text(encoding="utf-8"))
        maps = []
        seen = set()
        if args.reference_map_check:
            result = subprocess.run(
                [str(args.reference_map_check.resolve(strict=True)), "--references-json",
                 str(args.map_ini.resolve(strict=True))], capture_output=True, timeout=120, check=True)
            payload = json.loads(result.stdout)
            if payload.get("format") != "ep45-reference-map-refs-v1" or payload.get("nativeBehaviorVerified") is not False:
                raise ValueError("Unexpected reference map report")
            for m in payload["maps"]:
                map_id = m["id"]
                if type(map_id) is not int or not 0 <= map_id <= 65535 or map_id in seen:
                    raise ValueError("Invalid or duplicate reference map ID")
                seen.add(map_id)
                maps.append((map_id, m))
            if not maps or seen != set(catalog["mapIds"]):
                raise ValueError("Reference map IDs do not match supplied catalog")
        else:
            for raw_id, path in args.map:
                map_id = int(raw_id)
                if not 0 <= map_id <= 0xffffffff or map_id in seen:
                    raise ValueError("Invalid or duplicate input map ID")
                seen.add(map_id)
                maps.append((map_id, read("svmap", pathlib.Path(path))))
        report = audit(read("item", args.items), read("npcquest", args.npcquest), maps, catalog)
        report["mapSource"] = "authorized-reference" if args.reference_map_check else "parsec-diagnostic"
    except (OSError, ValueError, TypeError, KeyError, subprocess.SubprocessError) as error:
        print(f"World audit input failed: {error}", file=sys.stderr)
        return 2
    print(json.dumps(report, ensure_ascii=True, sort_keys=True))
    return 1 if report["issues"] else 0


if __name__ == "__main__":
    sys.exit(main())
