using System.Text;
using System.Text.Json;
using Parsec;
using Parsec.Common;
using Parsec.Shaiya.Ani;
using Parsec.Shaiya.Mlt;
using Parsec.Shaiya.Mon;
using Parsec.Shaiya.Monster;
using Parsec.Shaiya.Item;
using Parsec.Shaiya.Skill;
using Parsec.Shaiya.NpcQuest;

// Local, read-only diagnostic adapter. Actual decoding is performed by Parsec.
if (args.Length != 2 || (args[0] != "ani" && args[0] != "mlt" && args[0] != "mon" && args[0] != "monster" && args[0] != "item" && args[0] != "skill" && args[0] != "npcskill" && args[0] != "npcquest"))
{
    Console.Error.WriteLine("Usage: ParsecProbe ani|mlt|mon|monster|item|skill|npcskill|npcquest PATH");
    return 2;
}
try
{
    using var input = File.OpenRead(args[1]);
    if (input.Length < 1 || input.Length > 8 * 1024 * 1024)
        throw new InvalidDataException("Resource size outside probe budget");
    var data = new byte[(int)input.Length];
    input.ReadExactly(data);
    // Bound allocations before passing data to the upstream decoder.
    using var reader = new BinaryReader(new MemoryStream(data, writable: false));
    void Skip(long count)
    {
        if (count < 0 || count > reader.BaseStream.Length - reader.BaseStream.Position)
            throw new InvalidDataException("Truncated resource");
        reader.BaseStream.Position += count;
    }
    int Count(int maximum)
    {
        int count = reader.ReadInt32();
        if (count < 0 || count > maximum)
            throw new InvalidDataException("Resource count outside probe budget");
        return count;
    }
    void End()
    {
        if (reader.BaseStream.Position != reader.BaseStream.Length)
            throw new InvalidDataException("Unexpected trailing resource bytes");
    }
    if (args[0] == "ani")
    {
        if (data.AsSpan().StartsWith("ANI_V2"u8))
            throw new InvalidDataException("ANI_V2 is not accepted in the EP4 probe");
        Skip(8);
        int bones = reader.ReadUInt16();
        if (bones > 1024) throw new InvalidDataException("Bone count outside probe budget");
        for (int i = 0; i < bones; i++)
        {
            Skip(68);
            Skip((long)Count(100000) * 20);
            Skip((long)Count(100000) * 16);
        }
        End();
        var ani = ParsecReader.FromBuffer<Ani>("probe.ANI", data, Episode.EP4, Encoding.Latin1);
        if (ani.Episode != Episode.EP4 || ani.StartKeyframe > ani.EndKeyframe)
            throw new InvalidDataException("Unexpected animation version or frame range");
        if (!data.SequenceEqual(ani.GetBytes(Episode.EP4, Encoding.Latin1)))
            throw new InvalidDataException("ANI round-trip differs from input");
        Console.WriteLine(JsonSerializer.Serialize(new
        {
            format = "ANI", episode = "EP4", roundTrip = true,
            start = ani.StartKeyframe, end = ani.EndKeyframe,
            bones = ani.Bones.Select(b => new {
                parent = b.ParentBoneIndex, rotations = b.RotationFrames.Count,
                translations = b.TranslationFrames.Count
            })
        }));
    }
    else if (args[0] == "mlt")
    {
        Skip(3);
        for (int table = 0; table < 2; table++)
        {
            int count = Count(16384);
            for (int i = 0; i < count; i++) Skip(Count(1024));
        }
        Skip((long)Count(100000) * 12);
        End();
        var mlt = ParsecReader.FromBuffer<Mlt>("probe.MLT", data, Episode.EP4, Encoding.Latin1);
        // Preserve raw indices, including possible version-specific sentinels.
        Console.WriteLine(JsonSerializer.Serialize(new
        {
            format = "MLT", episode = "EP4",
            signatureHex = Convert.ToHexString(data.AsSpan(0, 3)),
            meshes = mlt.MeshNames, textures = mlt.TextureNames,
            records = mlt.Records.Select(r => new {
                mesh = r.MeshIndex, texture = r.TextureIndex, alpha = (int)r.AlphaBlendingMode
            })
        }));
    }
    else if (args[0] == "item" || args[0] == "skill" || args[0] == "npcskill")
    {
        if (Parsec.Shaiya.SData.SData.IsEncrypted(data))
            throw new InvalidDataException("Provide authorized plaintext SData");
        bool itemMode = args[0] == "item";
        int groups = Count(16384);
        int total = 0;
        for (int i = 0; i < groups; i++)
        {
            // Pinned Parsec EP4 branch: variable item count, exactly 3 skill
            // records per group; two length-prefixed strings per record.
            int records = itemMode ? Count(100000) : 3;
            total += records;
            if (total > 100000)
                throw new InvalidDataException("Total record count outside probe budget");
            for (int j = 0; j < records; j++)
            {
                Skip(Count(4096));
                Skip(Count(16384));
                Skip(itemMode ? 81 : 116);
            }
        }
        End();
        if (itemMode)
        {
            var item = ParsecReader.FromBuffer<Item>("Item.SData", data, Episode.EP4, Encoding.Latin1);
            if (!data.SequenceEqual(item.GetBytes(Episode.EP4, Encoding.Latin1)))
                throw new InvalidDataException("Item.SData round-trip differs from input");
            Console.WriteLine(JsonSerializer.Serialize(new
            {
                format = "Item.SData", episode = "EP4", roundTrip = true,
                groups = item.ItemGroups.Count,
                records = item.ItemGroups.SelectMany((g, index) => g.ItemDefinitions.Select(r => new
                {
                    groupIndex = index, name = r.Name, description = r.Description,
                    itemType = r.ItemType, itemTypeId = r.ItemTypeId, model = r.Model, icon = r.Icon,
                    minLevel = r.MinLevel, country = r.Country, grow = r.Grow,
                    reqStr = r.ReqStr, reqDex = r.ReqDex, reqRec = r.ReqRec,
                    reqInt = r.ReqInt, reqWis = r.ReqWis, reqLuc = r.ReqLuc,
                    range = r.Range, attackTime = r.AttackTime, slot = r.Slot, quality = r.Quality,
                    attack = r.Attack, attackAdd = r.AttackAdd, def = r.Def, resist = r.Resist,
                    hp = r.Hp, sp = r.Sp, mp = r.Mp, str = r.Str, dex = r.Dex, rec = r.Rec,
                    intel = r.Int, wis = r.Wis, luc = r.Luc, buyPrice = r.BuyPrice, sellPrice = r.SellPrice,
                    grade = r.Grade, drop = r.Drop, server = r.Server, count = r.Count
                }))
            }));
        }
        else
        {
            var skill = ParsecReader.FromBuffer<Skill>("Skill.SData", data, Episode.EP4, Encoding.Latin1);
            if (!data.SequenceEqual(skill.GetBytes(Episode.EP4, Encoding.Latin1)))
                throw new InvalidDataException("Skill.SData round-trip differs from input");
            Console.WriteLine(JsonSerializer.Serialize(new
            {
                format = args[0] == "npcskill" ? "NpcSkill.SData" : "Skill.SData", episode = "EP4", roundTrip = true,
                groups = skill.SkillGroups.Count, recordsPerGroup = 3,
                records = skill.SkillGroups.SelectMany((g, index) => g.SkillDefinitions.Select(r => new
                {
                    groupIndex = index, upstreamSkillId = r.SkillId, name = r.Name, description = r.Description,
                    skillLevel = r.SkillLevel, requiredLevel = r.RequiredLevel,
                    icon = r.Icon, animation = r.Animation, sound = r.Sound,
                    grow = r.Grow, point = r.Point, typeAttack = r.TypeAttack, typeEffect = r.TypeEffect,
                    typeDetail = r.TypeDetail, sp = r.SP, mp = r.MP, readyTime = r.ReadyTime,
                    resetTime = r.ResetTime, attackRange = r.AttackRange, targetType = r.TargetType,
                    keepTime = r.KeepTime, prevSkill = r.PrevSkill, successValue = r.SuccessValue,
                    damageHP = r.DamageHP, damageSP = r.DamageSP, damageMP = r.DamageMP,
                    timeDamageHP = r.TimeDamageHP, addDamageHP = r.AddDamageHP,
                    abilityType1 = r.AbilityType1, abilityValue1 = r.AbilityValue1,
                    abilityType2 = r.AbilityType2, abilityValue2 = r.AbilityValue2,
                    abilityType3 = r.AbilityType3, abilityValue3 = r.AbilityValue3,
                    healHP = r.HealHP, healSP = r.HealSP, healMP = r.HealMP,
                    changeType = r.ChangeType, changeLevel = r.ChangeLevel
                }))
            }));
        }
    }
    else if (args[0] == "npcquest")
    {
        if (Parsec.Shaiya.SData.SData.IsEncrypted(data))
            throw new InvalidDataException("Provide authorized plaintext NpcQuest.SData");
        void Text() => Skip(Count(16384));
        void Links() => Skip((long)Count(65535) * 2);
        for (int group = 0; group < 13; group++)
        {
            int count = Count(16384);
            for (int i = 0; i < count; i++)
            {
                Skip(group == 0 ? 4 : 3);
                Skip(16);
                Text(); Text();
                if (group == 0) Skip((long)Count(65535) * 2);
                if (group == 1)
                    for (int j = 0; j < 3; j++) { Skip(14); Text(); Skip(4); }
                Links(); Links();
            }
        }
        for (int i = 0; i < 65536; i++) { Links(); Links(); }
        int quests = Count(65535);
        for (int i = 0; i < quests; i++)
        {
            Skip(2); Text(); Text();
            Skip(87 + 3 * 26);
            for (int j = 0; j < 7; j++) Text();
        }
        End();
        var q = ParsecReader.FromBuffer<NpcQuest>("NpcQuest.SData", data, Episode.EP4, Encoding.Latin1);
        if (!data.SequenceEqual(q.GetBytes(Episode.EP4, Encoding.Latin1)))
            throw new InvalidDataException("NpcQuest.SData round-trip differs from input");
        object Npc(NpcQuestBaseNpc n) => new {
            type = (byte)n.NpcType, typeId = n.NpcTypeId, model = n.Model, name = n.Name,
            moveDistance = n.MoveDistance, moveSpeed = n.MoveSpeed, faction = (int)n.Faction,
            inQuestIds = n.InQuestIds, outQuestIds = n.OutQuestIds
        };
        Console.WriteLine(JsonSerializer.Serialize(new
        {
            format = "NpcQuest.SData", episode = "EP4", roundTrip = true,
            merchants = q.Merchants.Select(n => new { npc = Npc(n),
                merchantType = (byte)n.MerchantType,
                items = n.Items.Select(i => new { itemType = i.ItemType, itemTypeId = i.ItemTypeId }) }),
            gatekeepers = q.Gatekeepers.Select(n => new { npc = Npc(n),
                targets = n.GateTargets.Select(g => new { mapId = g.MapId, name = g.TargetName,
                    cost = g.Cost, x = g.Position.X, y = g.Position.Y, z = g.Position.Z }) }),
            standard = new { blacksmiths = q.Blacksmiths.Select(Npc), pvpManagers = q.PvpManagers.Select(Npc),
                gamblingHouses = q.GamblingHouses.Select(Npc), warehouses = q.Warehouses.Select(Npc),
                normalNpcs = q.NormalNpcs.Select(Npc), guards = q.Guards.Select(Npc),
                animals = q.Animals.Select(Npc), apprentices = q.Apprentices.Select(Npc),
                guildMasters = q.GuildMasters.Select(Npc), deadNpcs = q.DeadNpcs.Select(Npc),
                combatCommanders = q.CombatCommanders.Select(Npc) },
            itemLinks = q.QuestLinks.Select((link, index) => new { index,
                start = link.StartQuestIds, end = link.EndQuestIds }).Where(l => l.start.Count != 0 || l.end.Count != 0),
            quests = q.Quests.Select(r => new { id = r.Id, name = r.Name, minLevel = r.MinLevel,
                maxLevel = r.MaxLevel, previousQuestId = r.PreviousQuestId,
                startNpcType = r.StartNpcType, startNpcId = r.StartNpcId,
                endNpcType = r.EndNpcType, endNpcId = r.EndNpcId,
                requiredItems = r.RequiredItems.Select(i => new { type = i.Type, typeId = i.TypeId, count = i.Count }),
                farmItems = r.FarmItems.Select(i => new { type = i.Type, typeId = i.TypeId, count = i.Count }),
                requiredMobId1 = r.RequiredMobId1, requiredMobCount1 = r.RequiredMobCount1,
                requiredMobId2 = r.RequiredMobId2, requiredMobCount2 = r.RequiredMobCount2,
                results = r.Results.Select(s => new { exp = s.Exp, money = s.Money,
                    itemType = s.ItemType1, itemTypeId = s.ItemTypeId1, nextQuestId = s.NextQuestId }) })
        }));
    }
    else if (args[0] == "monster")
    {
        if (Parsec.Shaiya.SData.SData.IsEncrypted(data))
            throw new InvalidDataException("Provide authorized plaintext Monster.SData");
        int records = Count(100000);
        for (int i = 0; i < records; i++)
        {
            Skip(Count(1024)); // Name
            Skip(31); // Fixed fields in the pinned MonsterRecord layout
        }
        End();
        var monsters = ParsecReader.FromBuffer<Monster>("Monster.SData", data, Episode.EP4, Encoding.Latin1);
        if (!data.SequenceEqual(monsters.GetBytes(Episode.EP4, Encoding.Latin1)))
            throw new InvalidDataException("Monster.SData round-trip differs from input");
        Console.WriteLine(JsonSerializer.Serialize(new
        {
            format = "Monster.SData", episode = "EP4", roundTrip = true,
            records = monsters.Records.Select((r, index) => new
            {
                index, name = r.MobName, modelId = r.ModelId, level = r.Level,
                ai = r.Ai, hp = r.Hp, day = r.Day, size = r.Size, element = r.Element,
                normalTime = r.NormalTime, normalStep = r.NormalStep,
                chaseTime = r.ChaseTime, chaseStep = r.ChaseStep,
                attackType1 = r.AttackType1, attackAni1 = r.AttackAni1,
                attackType2 = r.AttackType2, attackAni2 = r.AttackAni2,
                attackType3 = r.AttackType3, attackAni3 = r.AttackAni3,
                attackPlus3 = r.AttackPlus3, questItemId = r.QuestItemId
            })
        }));
    }
    else
    {
        // Restrict this EP4 diagnostic to the older MO2 layout. MO4 is not
        // accepted without version-specific evidence.
        if (!data.AsSpan().StartsWith("MO2"u8))
            throw new InvalidDataException("Only MO2 is accepted in the EP4 MON probe");
        Skip(3);
        int records = Count(16384);
        for (int i = 0; i < records; i++)
        {
            Skip(Count(1024)); // Name
            Skip(1); // Unknown byte
            for (int j = 0; j < 17; j++) Skip(Count(1024)); // ANI/WAV/effect references
            int objects = Count(4096);
            for (int j = 0; j < objects; j++)
            {
                Skip(Count(1024));
                Skip(Count(1024));
            }
            Skip(4); // Height
            Skip((long)Count(100000) * 8); // Bone/effect pairs
        }
        End();
        var mon = ParsecReader.FromBuffer<Mon>("probe.MON", data, Episode.EP4, Encoding.Latin1);
        if (!data.SequenceEqual(mon.GetBytes(Episode.EP4, Encoding.Latin1)))
            throw new InvalidDataException("MON round-trip differs from input");
        Console.WriteLine(JsonSerializer.Serialize(new
        {
            format = "MON", episode = "EP4", signature = mon.Signature, roundTrip = true,
            records = mon.Records.Select((r, index) => new
            {
                index, name = r.Name, unknown = r.Unknown, height = r.Height,
                animations = new { walk = r.WalkAnimation, run = r.RunAnimation,
                    jumpAttack1 = r.JumpAttack1Animation, attack2 = r.Attack2Animation,
                    attack3 = r.Attack3Animation, death = r.DeathAnimation,
                    breath = r.BreathAnimation, damage = r.DamageAnimation, idle = r.IdleAnimation },
                sounds = new { attack1 = r.Attack1Wav, attack2 = r.Attack2Wav,
                    attack3 = r.Attack3Wav, death = r.DeathWav },
                effects = new { attack1 = r.Attack1Effect, attack2 = r.Attack2Effect,
                    attack3 = r.Attack3Effect, death = r.DieEffect },
                objects = r.Objects.Select(o => new { mesh = o.MeshName, texture = o.TextureName }),
                boneEffects = r.Effects.Select(e => new { bone = e.BoneId, effect = e.EffectId })
            })
        }));
    }
    return 0;
}
catch (Exception e)
{
    Console.Error.WriteLine(e.Message);
    return 1;
}
