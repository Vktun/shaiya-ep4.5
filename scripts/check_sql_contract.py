#!/usr/bin/env python3
"""Check visible SQL Server metadata before isolated EP4.5 startup."""
import argparse
import json
import sys

# Ordered stages: a later stage includes the earlier prerequisites.
# Counts are positional arguments used by the pinned reference callers,
# including literal arguments and OUTPUT parameters, not return values.
DEFS = ("Mobs", "Items", "Skills", "MobItems", "MobSkills",
        "BaseItemDefs", "ExpDefs", "StatusDefs")
ROSTER = {
    "usp_Read_WorldInfo_E": 0, "usp_Save_WorldInfo_E": 1,
    "usp_Read_User_MaxGrow_R": 2, "usp_Read_Chars_R": 2,
    "usp_Read_Char_Items_Simple_R": 3, "usp_Create_Char_R": 36,
    "usp_Save_Char_Item_Add_E": 18, "usp_Save_Char_Country_E": 4,
    "usp_Delete_Char_E": 2, "usp_Delete_Char_Request_E": 2,
}
SELECTION = {
    "usp_Read_Chars_Detail2_R": 1, "usp_Read_Char_Items_Detail_R": 1,
    "usp_Read_User_StoredItems_Detail_R": 2, "usp_Read_Char_Skills_R": 1,
    "usp_Read_Char_ApplySkills_R": 1, "usp_Read_Char_Quest_R": 1,
    "usp_Read_Char_FinishedQuest_R": 1, "usp_Read_Char_QuickSlots_R": 1,
    "usp_Read_Char_SavePoint": 1, "usp_Read_Chars_PointLog_R": 1,
    "usp_Read_User_StoredPointItems": 1, "usp_Read_User_CashPoint_NCash": 3,
    "usp_Read_Char_GuildJoinDate_R": 1, "usp_Read_Char_ConcernMarket_R": 1,
}
OPTIONAL_SELECTION = ("usp_Read_FriendChar_R", "usp_Read_BanChar_R",
                      "usp_Read_User_GiftPointItemNotify")
STAGES = ("login", "roster", "selection")
CATALOGS = ("PS_UserData", "PS_GameData", "PS_GameDefs")


def requirements(stage):
    if stage not in STAGES:
        raise ValueError("Unknown stage")
    result = {"PS_UserData": {"tables": {"Users_Master": ("UserUID", "UserID")}, "procedures": {}}}
    if stage != "login":
        result["PS_GameDefs"] = {"tables": {}, "procedures": {
            "usp_Read_" + name + "_R": 0 for name in DEFS}}
        result["PS_GameData"] = {"tables": {"Chars": (
            "ServerID", "UserUID", "CharID", "Slot", "Del")}, "procedures": dict(ROSTER)}
    if stage == "selection":
        result["PS_GameData"]["tables"]["Chars"] += ("RenameCnt", "RemainTime")
        result["PS_GameData"]["procedures"].update(SELECTION)
    return result


def inspect(cursor, catalog):
    if catalog not in CATALOGS:
        raise ValueError("Unknown database")
    # Fixed catalog identifiers only. No user data, definitions, or procedure
    # execution. LEFT JOIN retains zero-parameter procedures.
    prefix = "[" + catalog + "].sys."
    cursor.execute("SELECT t.name,c.name FROM " + prefix + "tables AS t JOIN " +
        prefix + "schemas AS s ON s.schema_id=t.schema_id JOIN " +
        prefix + "columns AS c ON c.object_id=t.object_id WHERE s.name=N'dbo'")
    tables = {}
    for name, column in cursor.fetchall():
        tables.setdefault(name, set()).add(column)
    cursor.execute("SELECT p.name,a.parameter_id,a.is_output FROM " +
        prefix + "procedures AS p JOIN " + prefix +
        "schemas AS s ON s.schema_id=p.schema_id LEFT JOIN " + prefix +
        "parameters AS a ON a.object_id=p.object_id AND a.parameter_id>0 WHERE s.name=N'dbo'")
    procedures = {}
    for name, ordinal, output in cursor.fetchall():
        params = procedures.setdefault(name, {})
        if ordinal is not None:
            params[int(ordinal)] = bool(output)
    return tables, procedures


def check(cursor, stage):
    required = requirements(stage)
    errors, warnings, checks = [], [], []
    for catalog, spec in required.items():
        try:
            tables, procedures = inspect(cursor, catalog)
        except Exception:
            errors.append(catalog + ": metadata query failed or database not visible")
            continue
        for table, columns in spec["tables"].items():
            for column in columns:
                key = catalog + ".dbo." + table + "." + column
                if column not in tables.get(table, set()):
                    errors.append(key + ": missing or not visible")
                else:
                    checks.append(key)
        for proc, count in spec["procedures"].items():
            key = catalog + ".dbo." + proc
            params = procedures.get(proc)
            if params is None:
                errors.append(key + ": missing or not visible")
            elif set(params) != set(range(1, count + 1)):
                errors.append(key + f": expected {count} positional parameters, visible {len(params)}; inspect defaults/signature")
            elif proc == "usp_Read_User_CashPoint_NCash" and not params.get(1):
                errors.append(key + ": first parameter must be OUTPUT")
            else:
                checks.append(key)
        if stage == "selection" and catalog == "PS_GameData":
            for proc in OPTIONAL_SELECTION:
                if set(procedures.get(proc, {})) != {1}:
                    warnings.append(catalog + ".dbo." + proc + ": optional read contract missing or different")
    return {
        "stage": stage, "status": "metadata_failed" if errors else "metadata_passed_only",
        "checked": checks, "errors": errors, "warnings": warnings,
        "not_verified": ["procedure results and behavior", "runtime permissions",
                         "EP4.5 version and resource rights", "SQL transaction integrity",
                         "other world assets and save procedures", "TCP and gameplay"],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--isolated-test", action="store_true", required=True)
    parser.add_argument("--stage", choices=STAGES, required=True)
    args = parser.parse_args()
    try:
        from verify_character_persistence import connect
        db = connect(database="master")
        try:
            report = check(db.cursor(), args.stage)
        finally:
            db.close()
        print(json.dumps(report, ensure_ascii=False, indent=2))
        return 1 if report["errors"] else 0
    except Exception as error:
        print("SQL metadata unavailable (" + type(error).__name__ + ")", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
