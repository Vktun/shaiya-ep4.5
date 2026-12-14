using System.Text;
using System.Text.Json;
using Parsec;
using Parsec.Common;
using Parsec.Shaiya.Ani;
using Parsec.Shaiya.Mlt;

// Local, read-only diagnostic adapter. Actual decoding is performed by Parsec.
if (args.Length != 2 || (args[0] != "ani" && args[0] != "mlt"))
{
    Console.Error.WriteLine("Usage: ParsecProbe ani|mlt PATH");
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
    else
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
    return 0;
}
catch (Exception e)
{
    Console.Error.WriteLine(e.Message);
    return 1;
}
