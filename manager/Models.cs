using System.Text.Json.Serialization;

namespace HoircManager;

internal sealed class BuildProfile
{
    public int Schema { get; set; } = 1;
    public string Status { get; set; } = "candidate";
    public string Version { get; set; } = "";
    public string Sha256 { get; set; } = "";
    public string Branch { get; set; } = "";
    public string Revision { get; set; } = "";
    public string SteamBuild { get; set; } = "";
    public long FileSize { get; set; }
    public uint ImageSize { get; set; }
    public uint PeChecksum { get; set; }
    public uint HourlyTickRva { get; set; }
    public uint DayGetterRva { get; set; }
    public uint MonthGetterRva { get; set; }
    public int PatchLength { get; set; } = 21;
    public uint DateObjectOffset { get; set; } = 0x460;
    public uint EncodedDateOffset { get; set; } = 0x468;
    public uint YearOffset { get; set; } = 0x478;
    public uint MonthLengthOffset { get; set; } = 0x47C;
    public uint DayOffset { get; set; } = 0x480;
    public uint DayYearOffset { get; set; } = 0x484;
    public uint MonthOffset { get; set; } = 0x488;
    public uint ObjectEncodedOffset { get; set; } = 0x8;
    public uint GameStateReadSize { get; set; } = 0x490;
    public string HourlyPrologue { get; set; } = "";
    public string DayGetterPrologue { get; set; } = "";
    public string MonthGetterPrologue { get; set; } = "";
    public string DiscoveredAtUtc { get; set; } = "";
    [JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)]
    public VerificationInfo? Verification { get; set; }
}

internal sealed class VerificationInfo
{
    public string VerifiedAtUtc { get; set; } = "";
    public int Samples { get; set; }
    public int DayRollovers { get; set; }
    public string FirstDate { get; set; } = "";
    public string LastDate { get; set; } = "";
    public string Method { get; set; } = "read-only-hourly-probe";
}

internal sealed class GameMetadata
{
    public string Version { get; set; } = "";
    public string RawVersion { get; set; } = "";
    public string Branch { get; set; } = "";
    public string Revision { get; set; } = "";
    public string SteamBuild { get; set; } = "";
}
