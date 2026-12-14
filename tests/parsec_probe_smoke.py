"""Synthetic-only test of the pinned Parsec integration."""
import json
import pathlib
import struct
import subprocess
import sys
import tempfile

dll = pathlib.Path(sys.argv[1]).resolve(strict=True)
with tempfile.TemporaryDirectory() as tmp:
    path = pathlib.Path(tmp) / "fixture"
    def call(kind, data, success=True):
        path.write_bytes(data)
        result = subprocess.run(["dotnet", str(dll), kind, str(path)],
                                capture_output=True, timeout=15)
        assert (result.returncode == 0) == success, (result.stdout, result.stderr)
        return json.loads(result.stdout) if success else None
    # Legacy animation: one bone, identity matrix, one quaternion and translation.
    ani = struct.pack("<IIHi16fiI4fiI3f", 0, 10, 1, -1,
                      *(float(i % 5 == 0) for i in range(16)),
                      1, 0, 0, 0, 0, 1, 1, 0, 1, 2, 3)
    result = call("ani", ani)
    assert result["roundTrip"] and result["end"] == 10
    assert result["bones"] == [{"parent": -1, "rotations": 1, "translations": 1}]
    call("ani", b"ANI_V2" + ani, False)
    call("ani", ani[:-1], False)
    call("ani", ani + b"\0", False)
    bad = bytearray(ani)
    struct.pack_into("<i", bad, 78, 2147483647)
    call("ani", bad, False)
    def name(value):
        return struct.pack("<i", len(value) + 1) + value + b"\0"
    mlt = (b"MLT" + struct.pack("<i", 1) + name(b"part.3dc") +
           struct.pack("<i", 1) + name(b"part.dds") + struct.pack("<iiii", 1, 0, 0, 2))
    result = call("mlt", mlt)
    assert result["meshes"] == ["part.3dc"] and result["textures"] == ["part.dds"]
    assert result["records"] == [{"mesh": 0, "texture": 0, "alpha": 2}]
    call("mlt", mlt[:-1], False)
    call("mlt", b"MLT" + struct.pack("<i", 2147483647), False)
    # MO2: one record, nine animation references, four sounds, four effects.
    refs = [b"walk.ani", b"run.ani", b"attack.ani", b"", b"", b"die.ani",
            b"", b"", b"idle.ani", b"attack.wav", b"", b"", b"", b"hit.eft", b"", b"", b""]
    mon = (b"MO2" + struct.pack("<i", 1) + name(b"fixture") + b"\x07" +
           b"".join(name(ref) for ref in refs) + struct.pack("<i", 1) +
           name(b"mob.3dc") + name(b"mob.dds") + struct.pack("<fiii", 2.5, 1, 3, 9))
    result = call("mon", mon)
    assert result["roundTrip"] and result["signature"] == "MO2"
    mob = result["records"][0]
    assert mob["index"] == 0 and mob["name"] == "fixture" and mob["height"] == 2.5
    assert mob["animations"]["jumpAttack1"] == "attack.ani"
    assert mob["animations"]["idle"] == "idle.ani"
    assert mob["sounds"]["attack1"] == "attack.wav" and mob["effects"]["attack1"] == "hit.eft"
    assert mob["objects"] == [{"mesh": "mob.3dc", "texture": "mob.dds"}]
    assert mob["boneEffects"] == [{"bone": 3, "effect": 9}]
    for bad in (b"MO4"+mon[3:], b"BAD"+mon[3:], mon[:-1], mon+b"\0",
                b"MO2"+struct.pack("<i",2147483647)):
        call("mon", bad, False)
    # Fixed record body: 31 bytes after the name.
    body = struct.pack("<hhBiBBBiBiB7Bh", 1, 12, 3, 1500, 0, 2, 4,
                       1000, 2, 500, 3, 1, 2, 3, 4, 5, 6, 7, 90)
    monsters = struct.pack("<i", 2) + name(b"mob-a") + body + name(b"mob-b") + body
    result = call("monster", monsters)
    assert result["roundTrip"] and len(result["records"]) == 2
    record = result["records"][0]
    assert record["modelId"] == 1 and record["hp"] == 1500 and record["level"] == 12
    assert record["normalTime"] == 1000 and record["chaseTime"] == 500
    assert record["attackAni3"] == 6 and record["questItemId"] == 90
    for bad in (monsters[:-1], monsters+b"\0", struct.pack("<i",2147483647),
                b"0001CBCEBC5B2784D3FC9A2A9DB84D1C3FEB6E99"+b"\0"*24):
        call("monster", bad, False)
    # Run the separate explicit-index audit on the same synthetic files.
    monster_path = path.with_name("Monster.SData")
    mon_path = path.with_name("monster.MON")
    monster_path.write_bytes(monsters)
    mon_path.write_bytes(mon)
    audit = pathlib.Path(__file__).resolve().parents[1] / "tools/parsec-probe/audit_models.py"
    def cross(base):
        result = subprocess.run([sys.executable,str(audit),str(dll),str(monster_path),
                                 str(mon_path),"--index-base",str(base)],
                                capture_output=True,timeout=30)
        return result, json.loads(result.stdout)
    result, report = cross(1)
    assert result.returncode == 0 and report["resolved"] == 2 and report["unresolved"] == []
    result, report = cross(0)
    assert result.returncode == 1 and report["resolved"] == 0 and len(report["unresolved"]) == 2
    # EP4 Item: group count, record count, two names, 81 fixed bytes.
    item = bytearray(81)
    item[0:4] = bytes([1, 7, 3, 4])
    struct.pack_into("<H", item, 4, 42)
    struct.pack_into("<H", item, 26, 513)
    item[32] = 9
    struct.pack_into("<HH", item, 39, 123, 456)
    struct.pack_into("<II", item, 67, 30000, 15000)
    item[80] = 1
    item_data = (struct.pack("<ii", 2, 0) + struct.pack("<i", 1) +
                 name(b"sword") + name(b"fixture") + item)
    result = call("item", item_data)
    assert result["roundTrip"] and result["groups"] == 2
    row = result["records"][0]
    assert row["groupIndex"] == 1 and row["itemTypeId"] == 7
    assert row["minLevel"] == 42 and row["reqLuc"] == 513 and row["range"] == 9
    assert row["attack"] == 123 and row["attackAdd"] == 456
    assert row["buyPrice"] == 30000 and row["sellPrice"] == 15000
    for bad in (item_data[:-1], item_data+b"\0", item_data+b"\0"*50,
                struct.pack("<ii",1,2147483647)):
        call("item", bad, False)
    # EP4 Skill: exactly three records per group; no per-group count.
    def skill_row(level):
        body = bytearray(116)
        body[0] = level
        struct.pack_into("<H",body,8,20+level)
        struct.pack_into("<HH",body,40,11,22)
        struct.pack_into("<H",body,45,33)
        struct.pack_into("<H",body,68,444)
        body[93] = 5
        struct.pack_into("<H",body,94,666)
        struct.pack_into("<H",body,114,7)
        return name(b"skill")+name(b"fixture")+body
    skill_data = struct.pack("<i",2) + b"".join(skill_row(i) for i in (1,2,3,1,2,3))
    result = call("skill", skill_data)
    assert result["roundTrip"] and result["groups"] == 2 and result["recordsPerGroup"] == 3
    assert len(result["records"]) == 6
    row = result["records"][4]
    assert row["groupIndex"] == 1 and row["upstreamSkillId"] == 1 and row["skillLevel"] == 2
    assert row["requiredLevel"] == 22 and row["sp"] == 11 and row["mp"] == 22
    assert row["resetTime"] == 33 and row["damageHP"] == 444
    assert row["abilityType3"] == 5 and row["abilityValue3"] == 666 and row["changeLevel"] == 7
    for bad in (skill_data[:-1], skill_data+b"\0", skill_data+skill_row(4),
                struct.pack("<i",2147483647)):
        call("skill", bad, False)
    encrypted = b"0001CBCEBC5B2784D3FC9A2A9DB84D1C3FEB6E99"+b"\0"*24
    call("item", encrypted, False)
    call("skill", encrypted, False)
    result = call("npcskill", skill_data)
    assert result["format"] == "NpcSkill.SData" and result["records"][4]["damageHP"] == 444
    call("npcskill",skill_data[:-1],False)
    # EP4 NPC/quest: merchant, 12 empty NPC groups, 65536 item links, one quest.
    def plain_text(value):
        return struct.pack("<i",len(value))+value
    merchant = (struct.pack("<BhBiiii",1,12,2,5,10,20,0) +
                plain_text(b"merchant")+plain_text(b"welcome") +
                struct.pack("<iBB",1,1,7)+struct.pack("<ih",1,100)+struct.pack("<i",0))
    links = struct.pack("<iHi",1,100,0) + b"\0"*(65535*8)
    quest_fields = bytearray(87)
    struct.pack_into("<HH",quest_fields,0,10,60)
    struct.pack_into("<H",quest_fields,79,123)
    quest_fields[81] = 5
    reward = bytearray(26)
    struct.pack_into("<II",reward,14,1000,200)
    reward[22:24] = bytes([1,7])
    quest = (struct.pack("<H",100)+name(b"quest")+name(b"summary")+quest_fields+
             reward+bytes(52)+b"".join(plain_text(b"") for _ in range(7)))
    npc_data = struct.pack("<i",1)+merchant+b"\0"*(12*4)+links+struct.pack("<i",1)+quest
    result = call("npcquest",npc_data)
    assert result["roundTrip"] and result["merchants"][0]["npc"]["typeId"] == 12
    assert result["merchants"][0]["items"] == [{"itemType":1,"itemTypeId":7}]
    assert result["itemLinks"] == [{"index":0,"start":[100],"end":[]}]
    q = result["quests"][0]
    assert q["id"] == 100 and q["minLevel"] == 10 and q["maxLevel"] == 60
    assert q["requiredMobId1"] == 123 and q["requiredMobCount1"] == 5
    assert q["results"][0]["exp"] == 1000 and q["results"][0]["money"] == 200
    for bad in (npc_data[:-1],npc_data+b"\0",struct.pack("<i",2147483647),encrypted):
        call("npcquest",bad,False)
    # svmap: 8x8 bit mask, one entry in each list.
    import hashlib
    mask = bytes([0x81,0x03,0,0,0,0,0,0])
    box = struct.pack("<6f",1,2,3,4,5,6)
    vector = struct.pack("<3f",1,2,3)
    map_data = (struct.pack("<i",8)+mask+struct.pack("<i",4)+
                struct.pack("<i",1)+vector+
                struct.pack("<i",1)+box+struct.pack("<iII",1,123,5)+
                struct.pack("<iiii",1,2,12,1)+vector+struct.pack("<f",0.5)+
                struct.pack("<i",1)+vector+struct.pack("<iHHI",7,10,60,19)+vector+
                struct.pack("<iiii",1,0,1,0)+box+
                struct.pack("<i",1)+box+struct.pack("<ii",4,8))
    result = call("svmap",map_data)
    assert result["roundTrip"] and result["mapSize"] == 8 and result["cellSize"] == 4
    assert result["maskBytes"] == 8 and result["maskSetBits"] == 4
    assert result["maskSha256"] == hashlib.sha256(mask).hexdigest()
    assert result["monsterAreas"][0]["monsters"] == [{"mobId":123,"count":5}]
    assert result["npcs"][0]["npcId"] == 12 and result["npcs"][0]["positions"][0]["yaw"] == 0.5
    assert result["portals"][0]["targetMapId"] == 19 and result["portals"][0]["maxLevel"] == 60
    assert result["spawns"][0]["area"]["upper"] == {"x":4,"y":5,"z":6}
    assert result["namedAreas"][0]["nameId2"] == 8
    for bad in (map_data[:-1],map_data+b"\0",struct.pack("<i",2147483647),
                struct.pack("<i",3),map_data[:16]+struct.pack("<i",2147483647)):
        call("svmap",bad,False)
    # Cross-resource audit uses explicit SQL-derived ID catalogs, never row numbers.
    audit_script = pathlib.Path(__file__).resolve().parents[1] / "tools/parsec-probe/audit_world.py"
    items_path = path.with_name("Item.SData")
    npc_path = path.with_name("NpcQuest.SData")
    map_path = path.with_name("0.svmap")
    catalog_path = path.with_name("catalog.json")
    items_path.write_bytes(item_data)
    # Align fixture merchant type with svmap NPC type; link index 1*256+7.
    fixed_merchant = b"\x02" + merchant[1:]
    fixed_links = b"\0"*(263*8) + struct.pack("<iHi",1,100,0) + b"\0"*((65535-263)*8)
    fixed_npc = struct.pack("<i",1)+fixed_merchant+b"\0"*(12*4)+fixed_links+struct.pack("<i",1)+quest
    npc_path.write_bytes(fixed_npc)
    map_path.write_bytes(map_data)
    catalog_path.write_text(json.dumps({"mobIds":[123],"mapIds":[0,19]}),encoding="utf-8")
    command = [sys.executable,str(audit_script),str(dll),"--items",str(items_path),
               "--npcquest",str(npc_path),"--catalog",str(catalog_path),"--map","0",str(map_path)]
    def world_audit(expected):
        result = subprocess.run(command,capture_output=True,timeout=90)
        assert result.returncode == expected,(result.stdout,result.stderr)
        return json.loads(result.stdout) if expected != 2 else None
    report = world_audit(0)
    assert report["issues"] == [] and report["nativeBehaviorVerified"] is False
    assert report["checks"]["mob"] == 2 and report["checks"]["npc"] == 1
    # Deliberately break each catalog or cross-table reference.
    items_path.write_bytes(struct.pack("<i",0))
    npc_path.write_bytes(npc_data)
    catalog_path.write_text(json.dumps({"mobIds":[],"mapIds":[0]}),encoding="utf-8")
    report = world_audit(1)
    kinds = {issue["kind"] for issue in report["issues"]}
    assert {"missing-item","missing-mob","missing-map","missing-npc"} <= kinds
    catalog_path.write_text(json.dumps({"mobIds":[123,123],"mapIds":[0]}),encoding="utf-8")
    world_audit(2)
print("Pinned Parsec resource adapter and scoped world audit smoke passed.")
