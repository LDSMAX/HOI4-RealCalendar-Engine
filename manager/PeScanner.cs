using System.Buffers.Binary;
using System.Security.Cryptography;

namespace HoircManager;

internal sealed class SectionInfo
{
    public string Name { get; init; } = "";
    public uint VirtualSize { get; init; }
    public uint VirtualAddress { get; init; }
    public uint RawSize { get; init; }
    public uint RawPointer { get; init; }
}

internal sealed class PeImage
{
    public string Path { get; }
    public byte[] Data { get; }
    public string Sha256 { get; }
    public long FileSize => Data.LongLength;
    public uint ImageSize { get; private set; }
    public uint Checksum { get; private set; }
    public List<SectionInfo> Sections { get; } = new();

    private PeImage(string path, byte[] data, string sha256)
    {
        Path = path;
        Data = data;
        Sha256 = sha256;
    }

    public static PeImage Load(string path)
    {
        var data = File.ReadAllBytes(path);
        var image = new PeImage(
            System.IO.Path.GetFullPath(path),
            data,
            Convert.ToHexString(SHA256.HashData(data)));
        image.ParsePe();
        return image;
    }

    private void ParsePe()
    {
        if (Data.Length < 0x100 ||
            BinaryPrimitives.ReadUInt16LittleEndian(Data.AsSpan(0, 2)) != 0x5A4D)
        {
            throw new InvalidDataException("Not a PE file.");
        }

        var peOffset = BinaryPrimitives.ReadInt32LittleEndian(Data.AsSpan(0x3C, 4));
        if (peOffset < 0 || peOffset + 24 > Data.Length ||
            BinaryPrimitives.ReadUInt32LittleEndian(Data.AsSpan(peOffset, 4)) !=
                0x00004550)
        {
            throw new InvalidDataException("Invalid PE signature.");
        }

        var coff = peOffset + 4;
        var sectionCount =
            BinaryPrimitives.ReadUInt16LittleEndian(Data.AsSpan(coff + 2, 2));
        var optionalSize =
            BinaryPrimitives.ReadUInt16LittleEndian(Data.AsSpan(coff + 16, 2));
        var optional = coff + 20;
        if (optional + optionalSize > Data.Length || optionalSize < 0x40 ||
            BinaryPrimitives.ReadUInt16LittleEndian(Data.AsSpan(optional, 2)) !=
                0x20B)
        {
            throw new InvalidDataException("Expected a PE32+ Windows x64 image.");
        }

        ImageSize =
            BinaryPrimitives.ReadUInt32LittleEndian(Data.AsSpan(optional + 56, 4));
        Checksum =
            BinaryPrimitives.ReadUInt32LittleEndian(Data.AsSpan(optional + 64, 4));
        var sectionTable = optional + optionalSize;
        for (var i = 0; i < sectionCount; ++i)
        {
            var entry = sectionTable + i * 40;
            if (entry + 40 > Data.Length)
            {
                throw new InvalidDataException("Truncated section table.");
            }
            var nameBytes = Data.AsSpan(entry, 8);
            var zero = nameBytes.IndexOf((byte)0);
            var name = System.Text.Encoding.ASCII.GetString(
                zero >= 0 ? nameBytes[..zero] : nameBytes);
            Sections.Add(new SectionInfo
            {
                Name = name,
                VirtualSize =
                    BinaryPrimitives.ReadUInt32LittleEndian(Data.AsSpan(entry + 8, 4)),
                VirtualAddress =
                    BinaryPrimitives.ReadUInt32LittleEndian(Data.AsSpan(entry + 12, 4)),
                RawSize =
                    BinaryPrimitives.ReadUInt32LittleEndian(Data.AsSpan(entry + 16, 4)),
                RawPointer =
                    BinaryPrimitives.ReadUInt32LittleEndian(Data.AsSpan(entry + 20, 4)),
            });
        }
    }

    public SectionInfo? FindSection(string name) =>
        Sections.FirstOrDefault(section =>
            string.Equals(section.Name, name, StringComparison.Ordinal));

    public int RvaToOffset(uint rva)
    {
        foreach (var section in Sections)
        {
            var mappedSize = Math.Max(section.VirtualSize, section.RawSize);
            if (rva >= section.VirtualAddress &&
                rva - section.VirtualAddress < mappedSize)
            {
                var delta = rva - section.VirtualAddress;
                if (delta >= section.RawSize)
                {
                    throw new InvalidDataException(
                        $"RVA 0x{rva:X} has no backing file data.");
                }
                var offset = checked((int)(section.RawPointer + delta));
                if (offset < 0 || offset >= Data.Length)
                {
                    throw new InvalidDataException("RVA maps outside the file.");
                }
                return offset;
            }
        }
        throw new InvalidDataException($"RVA 0x{rva:X} is not mapped.");
    }

    public byte[] BytesAtRva(uint rva, int length)
    {
        var offset = RvaToOffset(rva);
        if (length < 0 || offset + length > Data.Length)
        {
            throw new InvalidDataException("RVA range exceeds file data.");
        }
        return Data.AsSpan(offset, length).ToArray();
    }

    public string? ValidateProfile(BuildProfile profile)
    {
        if (profile.Schema != 1) return "unsupported profile schema";
        if (!string.Equals(profile.Sha256, Sha256,
                           StringComparison.OrdinalIgnoreCase))
            return "SHA-256 differs";
        if (profile.FileSize != FileSize) return "file size differs";
        if (profile.ImageSize != ImageSize) return "PE image size differs";
        if (profile.PeChecksum != Checksum) return "PE checksum differs";
        if (profile.PatchLength < 14 || profile.PatchLength > 32)
            return "invalid patch length";
        try
        {
            var hourly =
                Convert.FromHexString(profile.HourlyPrologue);
            var day = Convert.FromHexString(profile.DayGetterPrologue);
            var month = Convert.FromHexString(profile.MonthGetterPrologue);
            if (hourly.Length != profile.PatchLength ||
                day.Length != 14 || month.Length != 14)
                return "profile signature length differs";
            return BytesAtRva(profile.HourlyTickRva, profile.PatchLength)
                       .AsSpan().SequenceEqual(hourly) &&
                   BytesAtRva(profile.DayGetterRva, 14)
                       .AsSpan().SequenceEqual(day) &&
                   BytesAtRva(profile.MonthGetterRva, 14)
                       .AsSpan().SequenceEqual(month)
                ? null
                : "target machine-code signature differs";
        }
        catch (Exception exception) when (
            exception is InvalidDataException or FormatException)
        {
            return exception.Message;
        }
    }
}

internal static class PeScanner
{
    private const string HourlyAnchor = "Hourly tick on ";
    private static readonly byte[] HourlyPushPrefix =
    {
        0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54,
        0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
    };
    private static readonly byte[] FrameSetupPrefix = { 0x48, 0x8D, 0xAC, 0x24 };
    private static readonly byte[] DayGetterSignature =
    {
        0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48,
        0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8,
    };
    private static readonly byte[] MonthGetterSignature =
    {
        0x8B, 0x51, 0x08, 0xB8, 0xAB, 0xAA, 0xAA,
        0x2A, 0x81, 0xEA, 0xC0, 0x55, 0x9C, 0x02,
    };

    public static BuildProfile Scan(PeImage image, GameMetadata metadata)
    {
        var rdata = image.FindSection(".rdata")
            ?? throw new InvalidDataException(".rdata section not found");
        var text = image.FindSection(".text")
            ?? throw new InvalidDataException(".text section not found");
        var pdata = image.FindSection(".pdata")
            ?? throw new InvalidDataException(".pdata section not found");

        var anchor = System.Text.Encoding.ASCII.GetBytes(HourlyAnchor);
        var rdataSpan = image.Data.AsSpan(
            checked((int)rdata.RawPointer), checked((int)rdata.RawSize));
        var anchorIndex = rdataSpan.IndexOf(anchor);
        if (anchorIndex < 0)
        {
            throw new InvalidDataException(
                "CHourlyTick diagnostic string was not found");
        }
        var anchorRva = rdata.VirtualAddress + (uint)anchorIndex;

        var hourlyCandidate = FindHourlyFunctions(image, text, pdata, anchorRva);
        if (hourlyCandidate is null)
        {
            throw new InvalidDataException(
                "No supported CHourlyTick candidate was found through " +
                "the string reference and .pdata boundary");
        }

        var dayRva = FindUniqueSignatureInText(image, text, DayGetterSignature);
        var monthRva =
            FindUniqueSignatureInText(image, text, MonthGetterSignature);
        var (begin, end) = hourlyCandidate.Value;
        if (!ContainsCallTo(image, text, begin, end, dayRva) ||
            !ContainsCallTo(image, text, begin, end, monthRva))
        {
            throw new InvalidDataException(
                "The day/month getter signatures were not called by CHourlyTick");
        }

        var dateObjectOffset = DeriveDateObjectOffset(
            image, text, begin, end, dayRva);
        if (dateObjectOffset == 0)
        {
            throw new InvalidDataException(
                "Could not derive the date object base offset from the " +
                "documented getter-call sequence");
        }
        var delta = (int)dateObjectOffset - 0x460;
        uint Shift(uint baseline) => unchecked((uint)((int)baseline + delta));
        var offsets = new Dictionary<string, uint>
        {
            ["date_object"] = dateObjectOffset,
            ["encoded_date"] = dateObjectOffset + 8,
            ["year"] = Shift(0x478),
            ["month_length"] = Shift(0x47C),
            ["day"] = Shift(0x480),
            ["day_year"] = Shift(0x484),
            ["month"] = Shift(0x488),
            ["object_encoded"] = 8,
            ["game_state_read_size"] = Shift(0x490),
        };
        foreach (var field in offsets.Values)
        {
            if (field >= 0x1000)
            {
                throw new InvalidDataException(
                    "Derived date structure offsets are outside the safe range");
            }
        }

        var hourlyPrologue = image.BytesAtRva(begin, 21);
        return new BuildProfile
        {
            Status = "candidate",
            Version = metadata.Version,
            Sha256 = image.Sha256,
            Branch = metadata.Branch,
            Revision = metadata.Revision,
            SteamBuild = metadata.SteamBuild,
            FileSize = image.FileSize,
            ImageSize = image.ImageSize,
            PeChecksum = image.Checksum,
            HourlyTickRva = begin,
            DayGetterRva = dayRva,
            MonthGetterRva = monthRva,
            PatchLength = hourlyPrologue.Length,
            DateObjectOffset = offsets["date_object"],
            EncodedDateOffset = offsets["encoded_date"],
            YearOffset = offsets["year"],
            MonthLengthOffset = offsets["month_length"],
            DayOffset = offsets["day"],
            DayYearOffset = offsets["day_year"],
            MonthOffset = offsets["month"],
            ObjectEncodedOffset = offsets["object_encoded"],
            GameStateReadSize = offsets["game_state_read_size"],
            HourlyPrologue = Convert.ToHexString(hourlyPrologue),
            DayGetterPrologue = Convert.ToHexString(DayGetterSignature),
            MonthGetterPrologue = Convert.ToHexString(MonthGetterSignature),
            DiscoveredAtUtc = DateTime.UtcNow.ToString("O"),
        };
    }

    private static (uint Begin, uint End)? FindHourlyFunctions(
        PeImage image,
        SectionInfo text,
        SectionInfo pdata,
        uint anchorRva)
    {
        var textSpan = image.Data.AsSpan(
            checked((int)text.RawPointer), checked((int)text.RawSize));
        var pdataSpan = image.Data.AsSpan(
            checked((int)pdata.RawPointer), checked((int)pdata.RawSize));
        for (var i = 0; i + 7 <= textSpan.Length; ++i)
        {
            if ((textSpan[i] & 0xF8) != 0x48 ||
                textSpan[i + 1] != 0x8D ||
                (textSpan[i + 2] & 0xC7) != 0x05)
            {
                continue;
            }
            var instructionRva =
                (long)text.VirtualAddress + i;
            var displacement =
                BinaryPrimitives.ReadInt32LittleEndian(textSpan.Slice(i + 3, 4));
            if (instructionRva + 7 + displacement != anchorRva)
            {
                continue;
            }

            for (var entry = 0; entry + 12 <= pdataSpan.Length; entry += 12)
            {
                var begin =
                    BinaryPrimitives.ReadUInt32LittleEndian(pdataSpan.Slice(entry, 4));
                var end =
                    BinaryPrimitives.ReadUInt32LittleEndian(pdataSpan.Slice(entry + 4, 4));
                if (instructionRva < begin || instructionRva >= end ||
                    end - begin < 21)
                {
                    continue;
                }
                var prologue = image.BytesAtRva(begin, 21);
                if (prologue.AsSpan(0, HourlyPushPrefix.Length)
                        .SequenceEqual(HourlyPushPrefix) &&
                    prologue.AsSpan(13, FrameSetupPrefix.Length)
                        .SequenceEqual(FrameSetupPrefix))
                {
                    return (begin, end);
                }
            }
        }
        return null;
    }

    private static uint FindUniqueSignatureInText(
        PeImage image, SectionInfo text, byte[] signature)
    {
        var textSpan = image.Data.AsSpan(
            checked((int)text.RawPointer), checked((int)text.RawSize));
        var found = new List<uint>();
        var cursor = 0;
        while (cursor <= textSpan.Length - signature.Length)
        {
            var relative = textSpan[cursor..].IndexOf(signature);
            if (relative < 0) break;
            var offset = cursor + relative;
            found.Add(text.VirtualAddress + (uint)offset);
            cursor = offset + 1;
        }
        if (found.Count != 1)
        {
            throw new InvalidDataException(
                $"Expected one getter signature, found {found.Count}");
        }
        return found[0];
    }

    private static bool ContainsCallTo(
        PeImage image,
        SectionInfo text,
        uint begin,
        uint end,
        uint target)
    {
        foreach (var call in FindCallsTo(image, text, begin, end, target))
        {
            _ = call;
            return true;
        }
        return false;
    }

    private static IEnumerable<int> FindCallsTo(
        PeImage image,
        SectionInfo text,
        uint begin,
        uint end,
        uint target)
    {
        var beginOffset = image.RvaToOffset(begin);
        var endOffset = image.RvaToOffset(end - 1) + 1;
        for (var i = beginOffset; i + 5 <= endOffset; ++i)
        {
            if (image.Data[i] != 0xE8) continue;
            var displacement =
                BinaryPrimitives.ReadInt32LittleEndian(
                    image.Data.AsSpan(i + 1, 4));
            var instructionRva =
                text.VirtualAddress + (uint)(i - text.RawPointer);
            if ((long)instructionRva + 5 + displacement == target)
            {
                yield return i;
            }
        }
    }

    private static uint DeriveDateObjectOffset(
        PeImage image,
        SectionInfo text,
        uint begin,
        uint end,
        uint dayGetterRva)
    {
        foreach (var call in FindCallsTo(
                     image, text, begin, end, dayGetterRva))
        {
            var i = call;
            if (i < 10) continue;
            // lea r14,[r15+disp32]; mov rcx,r14; call day_getter
            if (image.Data[i - 10] != 0x4D ||
                image.Data[i - 9] != 0x8D ||
                (image.Data[i - 8] & 0xC7) != 0x87 ||
                image.Data[i - 3] != 0x49 ||
                image.Data[i - 2] != 0x8B ||
                image.Data[i - 1] != 0xCE)
            {
                continue;
            }
            var displacement =
                BinaryPrimitives.ReadInt32LittleEndian(
                    image.Data.AsSpan(i - 7, 4));
            if (displacement >= 0 && displacement < 0x1000)
            {
                return (uint)displacement;
            }
        }
        return 0;
    }
}
