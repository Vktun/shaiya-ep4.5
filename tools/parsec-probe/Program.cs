using System.Text;
using System.Text.Json;
using Parsec;
using Parsec.Common;
using Parsec.Shaiya.Ani;
using Parsec.Shaiya.Mlt;
using Parsec.Shaiya.Mon;
using Parsec.Shaiya.Monster;

// Local, read-only diagnostic adapter. Actual decoding is performed by Parsec.
if (args.Length != 2 || (args[0] != "ani" && args[0] != "mlt" && args[0] != "mon" && args[0] != "monster"))
{
    Console.Error.WriteLine("Usage: ParsecProbe ani|mlt|mon|monster PATH");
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
