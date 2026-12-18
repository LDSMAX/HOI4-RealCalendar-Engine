using System.Diagnostics;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;
using Microsoft.Win32;

namespace HoircManager;

internal sealed class ManagerException : Exception
{
    public ManagerException(string message) : base(message) { }
}

internal static class GameLocator
{
    public static string Find(string? explicitPath)
    {
        if (!string.IsNullOrWhiteSpace(explicitPath))
        {
            return Validate(explicitPath);
        }

        var candidates = new List<string>();
        foreach (var registryPath in new[]
                 {
                     @"HKEY_CURRENT_USER\Software\Valve\Steam",
                     @"HKEY_LOCAL_MACHINE\SOFTWARE\WOW6432Node\Valve\Steam",
                 })
        {
            var steamRoot = Registry.GetValue(registryPath, "SteamPath", null)
                as string ?? Registry.GetValue(
                    registryPath, "InstallPath", null) as string;
            if (!string.IsNullOrWhiteSpace(steamRoot))
            {
                AddSteamLibraries(steamRoot, candidates);
            }
        }
        AddSteamLibraries(
            Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),
                "Steam"),
            candidates);
        candidates.Add(
            @"D:\Steam\steamapps\common\Hearts of Iron IV");
        candidates.Add(
            @"C:\Program Files (x86)\Steam\steamapps\common\Hearts of Iron IV");

        foreach (var candidate in candidates.Distinct(
                     StringComparer.OrdinalIgnoreCase))
        {
            if (File.Exists(Path.Combine(candidate, "hoi4.exe")))
            {
                return Path.GetFullPath(candidate);
            }
        }
        throw new ManagerException(
            "Hearts of Iron IV was not found. Pass --game <directory>.");
    }

    private static string Validate(string path)
    {
        var root = Path.GetFullPath(path.Trim().Trim('"'));
        if (File.Exists(root) &&
            string.Equals(Path.GetFileName(root), "hoi4.exe",
                StringComparison.OrdinalIgnoreCase))
        {
            root = Path.GetDirectoryName(root)!;
        }
        if (!File.Exists(Path.Combine(root, "hoi4.exe")))
        {
            throw new ManagerException(
                $"hoi4.exe was not found under {root}");
        }
        return root;
    }

    private static void AddSteamLibraries(
        string steamRoot, ICollection<string> candidates)
    {
        if (string.IsNullOrWhiteSpace(steamRoot)) return;
        candidates.Add(Path.Combine(
            steamRoot, "steamapps", "common", "Hearts of Iron IV"));
        var vdf = Path.Combine(
            steamRoot, "steamapps", "libraryfolders.vdf");
        if (!File.Exists(vdf)) return;
        foreach (Match match in Regex.Matches(
                     File.ReadAllText(vdf),
                     "\"path\"\\s+\"(?<path>[^\"]+)\""))
        {
            var library = match.Groups["path"].Value
                .Replace(@"\\", @"\");
            candidates.Add(Path.Combine(
                library, "steamapps", "common", "Hearts of Iron IV"));
        }
    }
}

internal static class ProcessRunner
{
    public static int Run(
        string fileName,
        IEnumerable<string> arguments,
        string? workingDirectory = null,
        bool echo = true)
    {
        var info = new ProcessStartInfo(fileName)
        {
            WorkingDirectory = workingDirectory ?? Environment.CurrentDirectory,
            UseShellExecute = false,
            RedirectStandardOutput = echo,
            RedirectStandardError = echo,
            CreateNoWindow = true,
        };
        foreach (var argument in arguments)
        {
            info.ArgumentList.Add(argument);
        }
        using var process = Process.Start(info)
            ?? throw new ManagerException($"Unable to start {fileName}");
        if (echo)
        {
            process.OutputDataReceived += (_, eventArgs) =>
            {
                if (eventArgs.Data is not null) Console.WriteLine(eventArgs.Data);
            };
            process.ErrorDataReceived += (_, eventArgs) =>
            {
                if (eventArgs.Data is not null) Console.Error.WriteLine(eventArgs.Data);
            };
            process.BeginOutputReadLine();
            process.BeginErrorReadLine();
        }
        process.WaitForExit();
        return process.ExitCode;
    }
}

internal static class RuntimeInstaller
{
    public static (string VersionDll, string ProbeDll) EnsureBuilt(
        string repositoryRoot)
    {
        var probeRoot = Path.Combine(repositoryRoot, "runtime_probe");
        var buildRoot = Path.Combine(probeRoot, "build");
        var versionDll = Path.Combine(buildRoot, "version.dll");
        var probeDll =
            Path.Combine(buildRoot, "hoi4_real_calendar_probe.dll");
        var newestSource = new[]
            {
                Path.Combine(probeRoot, "CMakeLists.txt"),
                Path.Combine(probeRoot, "src", "probe_dll.cpp"),
                Path.Combine(probeRoot, "proxy", "version_proxy.cpp"),
                Path.Combine(repositoryRoot, "src", "real_calendar.cpp"),
            }
            .Select(File.GetLastWriteTimeUtc)
            .Max();
        var mustConfigure = !File.Exists(
            Path.Combine(buildRoot, "CMakeCache.txt"));
        var mustBuild = mustConfigure ||
            !File.Exists(versionDll) || !File.Exists(probeDll) ||
            File.GetLastWriteTimeUtc(versionDll) < newestSource ||
            File.GetLastWriteTimeUtc(probeDll) < newestSource;
        if (!mustBuild) return (versionDll, probeDll);

        if (mustConfigure &&
            ProcessRunner.Run(
                "cmake",
                new[]
                {
                    "--fresh", "-S", probeRoot, "-B", buildRoot, "-G", "Ninja",
                },
                probeRoot) != 0)
        {
            throw new ManagerException(
                "CMake configuration failed. Install CMake and Ninja, or " +
                "build runtime_probe manually.");
        }
        if (ProcessRunner.Run(
                "cmake",
                new[] { "--build", buildRoot },
                probeRoot) != 0)
        {
            throw new ManagerException("Runtime probe build failed.");
        }
        return (versionDll, probeDll);
    }

    public static void Install(
        string repositoryRoot,
        string gameRoot,
        BuildProfile profile,
        bool force)
    {
        if (Process.GetProcessesByName("hoi4").Length > 0)
        {
            throw new ManagerException(
                "Close Hearts of Iron IV before installing a profile.");
        }

        var (sourceVersion, sourceProbe) =
            EnsureBuilt(repositoryRoot);
        var stateDir = Path.Combine(gameRoot, ".hoirc");
        var plugins = Path.Combine(gameRoot, "plugins");
        Directory.CreateDirectory(stateDir);
        Directory.CreateDirectory(plugins);
        var targetVersion = Path.Combine(gameRoot, "version.dll");
        var targetProbe = Path.Combine(
            plugins, "hoi4_real_calendar_probe.dll");
        var backupVersion = Path.Combine(
            stateDir, "version.dll.original");
        var manifestPath = Path.Combine(stateDir, "install.json");

        var sourceVersionHash = HashFile(sourceVersion);
        if (File.Exists(targetVersion) &&
            !File.Exists(manifestPath) &&
            !File.Exists(backupVersion))
        {
            var existingHash = HashFile(targetVersion);
            if (!string.Equals(existingHash, sourceVersionHash,
                               StringComparison.OrdinalIgnoreCase))
            {
                if (!force)
                {
                    throw new ManagerException(
                        "An unrelated version.dll already exists. " +
                        "Use --force to back it up and install HOIRC.");
                }
                File.Copy(targetVersion, backupVersion, false);
            }
        }

        File.Copy(sourceVersion, targetVersion, true);
        File.Copy(sourceProbe, targetProbe, true);
        new ProfileStore(repositoryRoot).WriteActiveProfile(gameRoot, profile);

        var flag = Path.Combine(gameRoot, "hoirc_enable_leap.flag");
        if (string.Equals(profile.Status, "verified",
                          StringComparison.OrdinalIgnoreCase))
        {
            File.WriteAllText(flag, "dynamic-profile-v1\n",
                              new ASCIIEncoding());
        }
        else
        {
            File.Delete(flag);
        }

        var manifest = new
        {
            installed_at = DateTime.Now.ToString("O"),
            game_path = gameRoot,
            game_sha256 = profile.Sha256,
            version_sha256 = HashFile(targetVersion),
            probe_sha256 = HashFile(targetProbe),
            profile_status = profile.Status,
            profile_version = profile.Version,
            had_existing_version = File.Exists(backupVersion),
        };
        File.WriteAllText(
            manifestPath,
            JsonSerializer.Serialize(
                manifest,
                new JsonSerializerOptions { WriteIndented = true }) +
            Environment.NewLine,
            new UTF8Encoding(false));
    }

    public static void Restore(string gameRoot)
    {
        if (Process.GetProcessesByName("hoi4").Length > 0)
        {
            throw new ManagerException(
                "Close Hearts of Iron IV before restoring the original game.");
        }
        var stateDir = Path.Combine(gameRoot, ".hoirc");
        var manifestPath = Path.Combine(stateDir, "install.json");
        var targetVersion = Path.Combine(gameRoot, "version.dll");
        var targetProbe = Path.Combine(
            gameRoot, "plugins", "hoi4_real_calendar_probe.dll");
        var backupVersion = Path.Combine(
            stateDir, "version.dll.original");

        if (!File.Exists(manifestPath))
        {
            if (!File.Exists(targetVersion) &&
                !File.Exists(targetProbe))
            {
                Console.WriteLine("Game is already using the original launch path.");
                return;
            }
            throw new ManagerException(
                "HOIRC files exist without .hoirc\\install.json; " +
                "refusing to delete an unverified version.dll.");
        }

        using var manifest = JsonDocument.Parse(
            File.ReadAllText(manifestPath));
        var expectedVersionHash =
            manifest.RootElement.TryGetProperty(
                "version_sha256", out var versionHash)
                ? versionHash.GetString()
                : null;
        if (File.Exists(targetVersion))
        {
            if (string.Equals(
                    HashFile(targetVersion), expectedVersionHash,
                    StringComparison.OrdinalIgnoreCase))
            {
                File.Delete(targetVersion);
            }
            else
            {
                Console.Error.WriteLine(
                    "warning: version.dll changed after installation; preserving it.");
            }
        }
        if (File.Exists(backupVersion))
        {
            File.Copy(backupVersion, targetVersion, true);
            Console.WriteLine("Restored the pre-existing third-party version.dll.");
        }
        if (File.Exists(targetProbe)) File.Delete(targetProbe);
        File.Delete(Path.Combine(gameRoot, "hoirc_enable_leap.flag"));
        File.Delete(Path.Combine(gameRoot, "hoirc_enable_paused_scan.flag"));
        File.Delete(Path.Combine(stateDir, "active_profile.ini"));
        File.Delete(manifestPath);
        if (Directory.Exists(stateDir) &&
            !Directory.EnumerateFileSystemEntries(stateDir).Any())
        {
            Directory.Delete(stateDir);
        }
    }

    private static string HashFile(string path) =>
        Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(path)));
}

internal static class ProbeLogAnalyzer
{
    private static readonly Regex SamplePattern = new(
        "sample=(?<sample>\\d+).*?raw_hours=(?<raw>-?\\d+) " +
        "hour=(?<hour>\\d+) fixed=(?<year>-?\\d+)-(?<month>\\d+)-" +
        "(?<day>\\d+) cache=(?<cyear>\\d+)-(?<cmonth>\\d+)-" +
        "(?<cday>\\d+) doy0=(?<doy>\\d+) " +
        "month_len=(?<month_len>\\d+) cache_match=(?<cache>\\d+)" +
        "(?: leap_cache_match=(?<leap>\\d+))? valid=(?<valid>\\d+)",
        RegexOptions.Compiled);

    public static VerificationInfo? Analyze(
        string logPath, BuildProfile profile, out string message)
    {
        if (!File.Exists(logPath))
        {
            message = "probe log not found";
            return null;
        }
        var lines = new List<string>();
        using (var stream = new FileStream(
                   logPath, FileMode.Open, FileAccess.Read,
                   FileShare.ReadWrite | FileShare.Delete))
        using (var reader = new StreamReader(
                   stream, Encoding.UTF8, detectEncodingFromByteOrderMarks: true))
        {
            while (reader.ReadLine() is { } line)
            {
                lines.Add(line);
            }
        }
        if (lines.Any(line =>
                line.Contains("unsupported_build", StringComparison.Ordinal) ||
                line.Contains("profile_load_failed", StringComparison.Ordinal) ||
                line.Contains("hook_signature_resolution_failed",
                    StringComparison.Ordinal)))
        {
            message = "probe reported a build/signature failure";
            return null;
        }
        if (!lines.Any(line =>
                line.Contains("hourly_hook_installed",
                    StringComparison.Ordinal)))
        {
            message = "CHourlyTick hook was not installed";
            return null;
        }
        var expectedLoad =
            $"profile_loaded status=candidate sha256={profile.Sha256}";
        if (!lines.Any(line =>
                line.Contains(expectedLoad,
                    StringComparison.OrdinalIgnoreCase)))
        {
            message =
                "log does not contain a read-only candidate load for this profile";
            return null;
        }
        if (lines.Any(line =>
                Regex.IsMatch(
                    line,
                    @"\bsequence_violation sample=\d+",
                    RegexOptions.CultureInvariant)))
        {
            message = "probe reported an hourly sequence violation";
            return null;
        }

        var samples = new List<Sample>();
        foreach (var line in lines)
        {
            var match = SamplePattern.Match(line);
            if (!match.Success) continue;
            samples.Add(new Sample(
                int.Parse(match.Groups["sample"].Value),
                long.Parse(match.Groups["raw"].Value),
                int.Parse(match.Groups["hour"].Value),
                int.Parse(match.Groups["year"].Value),
                int.Parse(match.Groups["month"].Value),
                int.Parse(match.Groups["day"].Value),
                int.Parse(match.Groups["cyear"].Value),
                int.Parse(match.Groups["cmonth"].Value),
                int.Parse(match.Groups["cday"].Value),
                int.Parse(match.Groups["cache"].Value),
                match.Groups["leap"].Success
                    ? int.Parse(match.Groups["leap"].Value)
                    : 0,
                int.Parse(match.Groups["valid"].Value)));
        }
        if (samples.Count < 24)
        {
            message =
                $"only {samples.Count} runtime samples; at least 24 are required";
            return null;
        }
        if (samples.Any(sample =>
                sample.Valid != 1 ||
                (sample.CacheMatch != 1 && sample.LeapMatch != 1)))
        {
            message = "one or more samples failed date-cache validation";
            return null;
        }

        var rollovers = 0;
        for (var i = 1; i < samples.Count; ++i)
        {
            var previous = samples[i - 1];
            var current = samples[i];
            if (current.Number != previous.Number + 1) continue;
            if (current.RawHours != previous.RawHours + 1)
            {
                message =
                    $"raw-hour discontinuity at sample {current.Number}";
                return null;
            }
            if (previous.Hour == 23 && current.Hour == 0 &&
                EffectiveDate(previous) != EffectiveDate(current))
            {
                ++rollovers;
            }
        }
        if (rollovers == 0)
        {
            message =
                "no rollover was observed; unpause a campaign and let at " +
                "least one full day pass";
            return null;
        }

        message =
            $"{samples.Count} samples, {rollovers} day rollover(s), no violations";
        return new VerificationInfo
        {
            VerifiedAtUtc = DateTime.UtcNow.ToString("O"),
            Samples = samples.Count,
            DayRollovers = rollovers,
            FirstDate = EffectiveDate(samples[0]),
            LastDate = EffectiveDate(samples[^1]),
        };
    }

    private static string EffectiveDate(Sample sample) =>
        $"{sample.CacheYear:D4}-{sample.CacheMonth:D2}-{sample.CacheDay:D2}";

    private sealed record Sample(
        int Number,
        long RawHours,
        int Hour,
        int Year,
        int Month,
        int Day,
        int CacheYear,
        int CacheMonth,
        int CacheDay,
        int CacheMatch,
        int LeapMatch,
        int Valid);
}
