#!/usr/bin/env python3
"""Offline acceptance evidence for a controlled move/kill/save/relogin run.

This validates supplied evidence; it does not start a server, perform combat,
authenticate observations or establish that a game is playable.
"""
import argparse
import hashlib
import json
from pathlib import Path
import sys

if __package__:
    from . import verify_character_persistence as persistence
    from .verify_original_client import REQUIRED, SCHEMA, read_manifest
else:
    import verify_character_persistence as persistence
    from verify_original_client import REQUIRED, SCHEMA, read_manifest

PLAN_SCHEMA = "ep45-move-combat-plan-v1"
OBS_SCHEMA = "ep45-operator-observations-v1"
STAGES = ("login", "select", "enter_map", "move", "normal_attack_kill",
          "logout_drain", "relogin", "final_logout_drain")
LIMIT = 1024 * 1024


def load(path):
    def unique(pairs):
        out = {}
        for key, value in pairs:
            if key in out:
                raise ValueError("Duplicate JSON key")
            out[key] = value
        return out
    with path.open("rb") as stream:
        raw = stream.read(LIMIT + 1)
    if len(raw) > LIMIT:
        raise ValueError("Evidence JSON exceeds size limit")
    return json.loads(raw, object_pairs_hook=unique), hashlib.sha256(raw).hexdigest()


def check_client(report, trusted):
    if (not isinstance(report, dict) or report.get("status") != "inspection_passed_only"
            or report.get("errors") != [] or report.get("fingerprints") != "matches_supplied_manifest"
            or report.get("observed_manifest") != {"schema": SCHEMA, "sha256": trusted}):
        raise ValueError("Client inspection must match an independently supplied baseline")
    files = report.get("files")
    if not isinstance(files, dict) or set(files) != set(REQUIRED):
        raise ValueError("Missing inspected client fingerprints")
    for key in REQUIRED:
        entry = files[key]
        if (not isinstance(entry, dict) or entry.get("sha256") != trusted[key]
                or type(entry.get("bytes")) is not int or entry["bytes"] <= 0):
            raise ValueError("Invalid inspected client file")
    pe = report.get("pe")
    if not isinstance(pe, dict) or pe.get("machine") != "i386" or pe.get("format") != "PE32":
        raise ValueError("Expected inspected x86 PE32 client")


def target_number(value):
    return persistence.number(value["value"] if isinstance(value, dict) else value)


def make_plan(client_report, trusted_manifest, before_path, expected_path):
    client, client_digest = load(client_report)
    trusted = read_manifest(trusted_manifest)
    check_client(client, trusted)
    before, before_digest = load(before_path)
    expected, expected_digest = load(expected_path)
    # Reuse the existing strict snapshot/expectation schema and nontrivial-write
    # validation. Baseline mismatches are expected here; we are not verifying a save.
    persistence.verify(before, before, before, expected)
    target = expected["core"]
    if not {"MapID", "PosX", "PosZ", "Exp"} <= set(target):
        raise ValueError("Plan must explicitly specify MapID, PosX, PosZ and Exp")
    if target_number(target["MapID"]) != persistence.number(before["core"]["MapID"]):
        raise ValueError("This controlled scenario requires the same map")
    if "Level" in target and target_number(target["Level"]) != persistence.number(before["core"]["Level"]):
        raise ValueError("Choose a kill that does not level up")
    delta = max(abs(target_number(target[k])-persistence.number(before["core"][k])) for k in ("PosX", "PosZ"))
    if delta < persistence.number("0.1"):
        raise ValueError("Plan requires an independently specified position change of at least 0.1")
    if target_number(target["Exp"]) <= persistence.number(before["core"]["Exp"]):
        raise ValueError("Choose an independently known positive experience reward")
    return {"schema": PLAN_SCHEMA, "identity": before["identity"],
            "client_report_sha256": client_digest, "client_sha256": trusted,
            "before_sha256": before_digest, "expected_sha256": expected_digest}


def verify_run(plan_path, client_report, trusted_manifest, before_path, expected_path,
               after_path, relog_path, observations_path):
    plan, plan_hash = load(plan_path)
    if plan != make_plan(client_report, trusted_manifest, before_path, expected_path):
        raise ValueError("Plan differs from current client report, baseline or expected changes")
    before, _ = load(before_path)
    expected, _ = load(expected_path)
    after, after_hash = load(after_path)
    relog, relog_hash = load(relog_path)
    observations, observations_hash = load(observations_path)
    if (not isinstance(observations, dict)
            or set(observations) != {"schema", "identity", "plan_sha256", "stages"}
            or observations["schema"] != OBS_SCHEMA
            or observations["identity"] != plan["identity"]
            or observations["plan_sha256"] != plan_hash):
        raise ValueError("Observations must refer to this exact plan and test identity")
    steps = observations["stages"]
    if not isinstance(steps, list) or len(steps) != len(STAGES):
        raise ValueError("Expected all eight ordered operator observations")
    for entry, stage in zip(steps, STAGES):
        if (not isinstance(entry, dict) or set(entry) != {"stage", "result", "note"}
                or entry["stage"] != stage or entry["result"] != "observed"
                or not isinstance(entry["note"], str) or not 1 <= len(entry["note"].strip()) <= 512):
            raise ValueError("Missing successful operator observation: " + stage)
    problems = persistence.verify(before, after, relog, expected)
    return {"status": "assertions_failed" if problems else "supplied_evidence_consistent_only",
            "identity": plan["identity"], "plan_sha256": plan_hash,
            "after_sha256": after_hash, "relog_sha256": relog_hash,
            "observations_sha256": observations_hash, "problems": problems,
            "operator_observations": "self_reported_not_authenticated",
            "not_verified": ["source and timing of supplied evidence", "original client provenance and EP4.5 version",
                             "server binary and actual packet exchanges", "actual attack and kill causality",
                             "character creation, skills, AI and complete gameplay",
                             "full database transaction integrity and production readiness"]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    for mode in ("prepare", "verify"):
        cmd = sub.add_parser(mode)
        for key in ("client-report", "trusted-manifest", "before", "expected"):
            cmd.add_argument("--"+key, type=Path, required=True)
        if mode == "prepare":
            cmd.add_argument("--output", type=Path, required=True)
        else:
            for key in ("plan", "after", "relog", "observations"):
                cmd.add_argument("--"+key, type=Path, required=True)
    args = parser.parse_args()
    try:
        common = (args.client_report, args.trusted_manifest, args.before, args.expected)
        if args.command == "prepare":
            plan = make_plan(*common)
            persistence.reserve(args.output, plan)
            print("Prepared controlled test plan; no gameplay has been verified.")
            return 0
        result = verify_run(args.plan, *common, args.after, args.relog, args.observations)
        print(json.dumps(result, ensure_ascii=True, indent=2))
        return 1 if result["problems"] else 0
    except Exception as error:
        # Input can include private SQL data or observations: do not dump them.
        if isinstance(error, ValueError) and type(error) is ValueError:
            # Own validation messages contain no SQL rows or credentials.
            print("Evidence blocked: " + str(error)[:200], file=sys.stderr)
        else:
            print("Evidence blocked or unavailable (" + type(error).__name__ + ")", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
