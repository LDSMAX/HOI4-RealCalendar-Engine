using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace HoircManager;

internal sealed class ProfileStore
{
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        PropertyNameCaseInsensitive = true,
        WriteIndented = true,
    };

    public string RepositoryRoot { get; }
    public string BundledDirectory =>
        Path.Combine(RepositoryRoot, "profiles");
    public string LocalDirectory { get; }

    public ProfileStore(string repositoryRoot, string? localDirectory = null)
    {
        RepositoryRoot = Path.GetFullPath(repositoryRoot);
        LocalDirectory = Path.GetFullPath(localDirectory ??
            Path.Combine(
                Environment.GetFolderPath(
                    Environment.SpecialFolder.LocalApplicationData),
                "HOIRC",
                "profiles"));
    }

    public static string FindRepositoryRoot(string? explicitRoot = null)
    {
        if (!string.IsNullOrWhiteSpace(explicitRoot))
        {
            var root = Path.GetFullPath(explicitRoot);
            if (LooksLikeRepository(root)) return root;
            throw new DirectoryNotFoundException(
                $"Not a HOIRC source/build directory: {root}");
        }

        foreach (var start in new[]
                 {
                     Directory.GetCurrentDirectory(),
                     AppContext.BaseDirectory,
                 })
        {
            var current = new DirectoryInfo(Path.GetFullPath(start));
            while (current is not null)
            {
                if (LooksLikeRepository(current.FullName))
                {
                    return current.FullName;
                }
                current = current.Parent;
            }
        }
        throw new DirectoryNotFoundException(
            "Could not locate the HOI4-RealCalendar-Engine repository. " +
            "Pass --repo <directory>.");
    }

    private static bool LooksLikeRepository(string path) =>
        File.Exists(Path.Combine(path, "runtime_probe", "CMakeLists.txt")) &&
        Directory.Exists(Path.Combine(path, "manager"));

    public BuildProfile? FindVerifiedMatch(PeImage image, out string? reason)
    {
        reason = null;
        foreach (var profile in LoadAll()
                     .OrderByDescending(profile =>
                         string.Equals(profile.Status, "verified",
                             StringComparison.OrdinalIgnoreCase)))
        {
            if (!string.Equals(profile.Sha256, image.Sha256,
                               StringComparison.OrdinalIgnoreCase))
                continue;
            reason = image.ValidateProfile(profile);
            return reason is null ? profile : null;
        }
        return null;
    }

    public List<BuildProfile> LoadAll()
    {
        var byHash = new Dictionary<string, BuildProfile>(
            StringComparer.OrdinalIgnoreCase);
        foreach (var directory in new[] { BundledDirectory, LocalDirectory })
        {
            if (!Directory.Exists(directory)) continue;
            foreach (var path in Directory.EnumerateFiles(
                         directory, "*.json", SearchOption.TopDirectoryOnly))
            {
                try
                {
                    var profile = JsonSerializer.Deserialize<BuildProfile>(
                        File.ReadAllText(path), JsonOptions);
                    if (profile is not null &&
                        !string.IsNullOrWhiteSpace(profile.Sha256))
                    {
                        // Local profiles override bundled profiles so a
                        // candidate can later be promoted in place.
                        byHash[profile.Sha256] = profile;
                    }
                }
                catch (Exception exception) when (
                    exception is IOException or JsonException)
                {
                    Console.Error.WriteLine(
                        $"warning: ignored invalid profile {path}: " +
                        exception.Message);
                }
            }
        }
        return byHash.Values.ToList();
    }

    public string SaveLocal(BuildProfile profile)
    {
        if (!Regex.IsMatch(profile.Sha256, "^[0-9A-Fa-f]{64}$"))
        {
            throw new InvalidDataException("Profile SHA-256 is invalid.");
        }
        Directory.CreateDirectory(LocalDirectory);
        var path = Path.Combine(
            LocalDirectory, profile.Sha256.ToUpperInvariant() + ".json");
        File.WriteAllText(
            path,
            JsonSerializer.Serialize(profile, JsonOptions) + Environment.NewLine,
            new UTF8Encoding(false));
        return path;
    }

    public void WriteActiveProfile(string gameRoot, BuildProfile profile)
    {
        var state = Path.Combine(gameRoot, ".hoirc");
        Directory.CreateDirectory(state);
        var text = new StringBuilder();
        text.AppendLine("# Generated by hoirc_manager. Local-only build profile.");
        text.AppendLine("schema=1");
        text.AppendLine($"status={profile.Status}");
        text.AppendLine($"version={profile.Version}");
        text.AppendLine($"sha256={profile.Sha256}");
        text.AppendLine($"image_size=0x{profile.ImageSize:X8}");
        text.AppendLine($"pe_checksum=0x{profile.PeChecksum:X8}");
        text.AppendLine($"file_size={profile.FileSize}");
        text.AppendLine($"hourly_tick_rva=0x{profile.HourlyTickRva:X8}");
        text.AppendLine($"day_getter_rva=0x{profile.DayGetterRva:X8}");
        text.AppendLine($"month_getter_rva=0x{profile.MonthGetterRva:X8}");
        text.AppendLine($"patch_length={profile.PatchLength}");
        text.AppendLine($"hourly_prologue={profile.HourlyPrologue}");
        text.AppendLine($"day_getter_prologue={profile.DayGetterPrologue}");
        text.AppendLine($"month_getter_prologue={profile.MonthGetterPrologue}");
        text.AppendLine(
            $"date_object_offset=0x{profile.DateObjectOffset:X8}");
        text.AppendLine(
            $"encoded_date_offset=0x{profile.EncodedDateOffset:X8}");
        text.AppendLine($"year_offset=0x{profile.YearOffset:X8}");
        text.AppendLine(
            $"month_length_offset=0x{profile.MonthLengthOffset:X8}");
        text.AppendLine($"day_offset=0x{profile.DayOffset:X8}");
        text.AppendLine($"day_year_offset=0x{profile.DayYearOffset:X8}");
        text.AppendLine($"month_offset=0x{profile.MonthOffset:X8}");
        text.AppendLine(
            $"object_encoded_offset=0x{profile.ObjectEncodedOffset:X8}");
        text.AppendLine(
            $"game_state_read_size=0x{profile.GameStateReadSize:X8}");
        File.WriteAllText(
            Path.Combine(state, "active_profile.ini"),
            text.ToString(),
            new ASCIIEncoding());
    }
}

internal static class GameMetadataReader
{
    public static GameMetadata Read(string gameRoot, string? exePath = null)
    {
        var metadata = new GameMetadata();
        var settingsPath = Path.Combine(gameRoot, "launcher-settings.json");
        if (File.Exists(settingsPath))
        {
            using var document = JsonDocument.Parse(
                File.ReadAllText(settingsPath));
            if (document.RootElement.TryGetProperty(
                    "version", out var version))
                metadata.Version = version.GetString() ?? "";
            if (document.RootElement.TryGetProperty(
                    "rawVersion", out var rawVersion))
                metadata.RawVersion = rawVersion.GetString() ?? "";
        }
        metadata.Branch = ReadText(Path.Combine(gameRoot, "hoi4_branch.txt"));
        metadata.Revision = ReadText(Path.Combine(gameRoot, "hoi4_rev.txt"));

        var current = new DirectoryInfo(gameRoot);
        for (var i = 0; i < 4 && current is not null; ++i, current = current.Parent)
        {
            var manifest =
                Path.Combine(current.FullName, "appmanifest_394360.acf");
            if (!File.Exists(manifest)) continue;
            var match = Regex.Match(
                File.ReadAllText(manifest),
                "\"buildid\"\\s+\"(?<id>\\d+)\"");
            if (match.Success)
            {
                metadata.SteamBuild = match.Groups["id"].Value;
                break;
            }
        }
        return metadata;
    }

    private static string ReadText(string path) =>
        File.Exists(path) ? File.ReadAllText(path).Trim() : "";
}
