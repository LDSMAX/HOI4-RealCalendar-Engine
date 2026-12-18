using System.Diagnostics;

namespace HoircManager;

internal static class Program
{
    private const string ToolVersion = "1.0.0";

    public static int Main(string[] args)
    {
        Console.OutputEncoding = System.Text.Encoding.UTF8;
        try
        {
            var options = ParseOptions(args);
            var command = options.Command;
            var repositoryRoot =
                ProfileStore.FindRepositoryRoot(options.Repository);
            var store = new ProfileStore(repositoryRoot, options.Store);

            return command switch
            {
                "help" => ShowHelp(),
                "status" => Status(options, store),
                "scan" => Scan(options, store),
                "install" => Install(options, store, launch: false),
                "verify" => Verify(options, store),
                "restore" => Restore(options),
                "manage" => Manage(options, store),
                _ => throw new ManagerException(
                    $"Unknown command '{command}'. Use help."),
            };
        }
        catch (Exception exception) when (
            exception is ManagerException or IOException or
            InvalidDataException or UnauthorizedAccessException)
        {
            Console.Error.WriteLine("ERROR: " + exception.Message);
            return 1;
        }
    }

    private static int Manage(Options options, ProfileStore store)
    {
        var context = ResolveProfile(options, store, saveCandidate: true);
        if (string.Equals(context.Profile.Status, "candidate",
                          StringComparison.OrdinalIgnoreCase))
        {
            var existingLog = Path.Combine(
                context.GameRoot, "hoi4_real_calendar_probe.log");
            var existingVerification = ProbeLogAnalyzer.Analyze(
                existingLog, context.Profile, out var existingMessage);
            if (existingVerification is not null)
            {
                context.Profile.Status = "verified";
                context.Profile.Verification = existingVerification;
                store.SaveLocal(context.Profile);
                Console.WriteLine(
                    "Existing runtime log passed; candidate promoted before launch: " +
                    existingMessage);
            }
        }
        PrintProfile(context.Profile, context.Validated);
        RuntimeInstaller.Install(
            store.RepositoryRoot,
            context.GameRoot,
            context.Profile,
            options.Force);
        Console.WriteLine(
            $"Installed profile: {context.Profile.Status} ({context.Profile.Version})");

        if (options.NoLaunch)
        {
            Console.WriteLine("Launch skipped (--no-launch).");
            return 0;
        }
        if (!string.Equals(context.Profile.Status, "verified",
                           StringComparison.OrdinalIgnoreCase))
        {
            return LaunchCandidateAndVerify(
                context.GameRoot, context.Profile, store, options.Quickstart);
        }
        LaunchGame(context.GameRoot, options.Quickstart);
        return 0;
    }

    private static int Install(
        Options options, ProfileStore store, bool launch)
    {
        var context = ResolveProfile(options, store, saveCandidate: true);
        PrintProfile(context.Profile, context.Validated);
        RuntimeInstaller.Install(
            store.RepositoryRoot,
            context.GameRoot,
            context.Profile,
            options.Force);
        Console.WriteLine(
            "HOIRC proxy, probe and active profile installed.");
        if (launch && context.Profile.Status == "verified")
        {
            LaunchGame(context.GameRoot, options.Quickstart);
        }
        return 0;
    }

    private static int Scan(Options options, ProfileStore store)
    {
        var gameRoot = GameLocator.Find(options.Game);
        var exe = options.ExePath ??
            Path.Combine(gameRoot, "hoi4.exe");
        var image = PeImage.Load(exe);
        var known = store.FindVerifiedMatch(image, out var mismatch);
        if (known is not null)
        {
            Console.WriteLine(
                $"Known build: {known.Status} {known.Version}");
            Console.WriteLine($"SHA-256: {image.Sha256}");
            return 0;
        }
        if (!string.IsNullOrWhiteSpace(mismatch))
        {
            Console.WriteLine(
                $"Matching hash cache failed validation: {mismatch}");
        }
        var metadata = GameMetadataReader.Read(gameRoot, exe);
        var profile = PeScanner.Scan(image, metadata);
        var saved = store.SaveLocal(profile);
        Console.WriteLine(
            "Unknown build scanned successfully; candidate profile created.");
        PrintProfile(profile, validated: true);
        Console.WriteLine($"Saved: {saved}");
        return 0;
    }

    private static int Verify(Options options, ProfileStore store)
    {
        var context = ResolveProfile(options, store, saveCandidate: false);
        if (string.Equals(context.Profile.Status, "verified",
                          StringComparison.OrdinalIgnoreCase))
        {
            var logPath = Path.Combine(
                context.GameRoot, "hoi4_real_calendar_probe.log");
            var verification = ProbeLogAnalyzer.Analyze(
                logPath, context.Profile, out var message);
            Console.WriteLine("Runtime verification: " + message);
            Console.WriteLine(
                verification is null
                    ? "Profile remains verified, but the latest log is incomplete."
                    : "Profile is already verified and the latest log passed.");
            return verification is null ? 2 : 0;
        }
        return VerifyCandidate(context.GameRoot, context.Profile, store)
            ? 0
            : 2;
    }

    private static int Status(Options options, ProfileStore store)
    {
        var gameRoot = GameLocator.Find(options.Game);
        var exe = options.ExePath ?? Path.Combine(gameRoot, "hoi4.exe");
        var image = PeImage.Load(exe);
        var metadata = GameMetadataReader.Read(gameRoot, exe);
        var known = store.FindVerifiedMatch(image, out var mismatch);
        Console.WriteLine($"Game: {gameRoot}");
        Console.WriteLine($"Version: {metadata.Version}");
        Console.WriteLine($"Steam build: {metadata.SteamBuild}");
        Console.WriteLine($"SHA-256: {image.Sha256}");
        Console.WriteLine(
            $"PE: size=0x{image.ImageSize:X8} checksum=0x{image.Checksum:X8}");
        if (known is not null)
        {
            Console.WriteLine($"Profile: {known.Status}");
            Console.WriteLine(
                $"Verification: {known.Verification?.Samples ?? 0} samples, " +
                $"{known.Verification?.DayRollovers ?? 0} rollovers");
        }
        else
        {
            Console.WriteLine(
                "Profile: unknown or invalid" +
                (string.IsNullOrWhiteSpace(mismatch)
                    ? ""
                    : $" ({mismatch})"));
        }
        var installed = Path.Combine(gameRoot, ".hoirc", "active_profile.ini");
        Console.WriteLine(
            $"Active profile file: {(File.Exists(installed) ? installed : "not installed")}");
        Console.WriteLine(
            $"Game running: {(Process.GetProcessesByName("hoi4").Length > 0 ? "yes" : "no")}");
        return 0;
    }

    private static int Restore(Options options)
    {
        var gameRoot = GameLocator.Find(options.Game);
        RuntimeInstaller.Restore(gameRoot);
        Console.WriteLine("HOIRC probe removed; the original game launch path is restored.");
        return 0;
    }

    private static ProfileContext ResolveProfile(
        Options options, ProfileStore store, bool saveCandidate)
    {
        var gameRoot = GameLocator.Find(options.Game);
        var exe = options.ExePath ?? Path.Combine(gameRoot, "hoi4.exe");
        var image = PeImage.Load(exe);
        var known = store.FindVerifiedMatch(image, out var mismatch);
        if (known is not null)
        {
            return new ProfileContext(
                gameRoot, known, Validated: true);
        }

        // A local candidate with the exact same hash is loaded directly.
        var candidate = store.LoadAll().FirstOrDefault(profile =>
            string.Equals(profile.Sha256, image.Sha256,
                StringComparison.OrdinalIgnoreCase) &&
            string.Equals(profile.Status, "candidate",
                StringComparison.OrdinalIgnoreCase));
        if (candidate is not null)
        {
            var candidateMismatch = image.ValidateProfile(candidate);
            if (candidateMismatch is null)
            {
                return new ProfileContext(
                    gameRoot, candidate, Validated: true);
            }
            mismatch = candidateMismatch;
        }

        Console.WriteLine(
            "Unknown or stale build signature; starting offline scan..." +
            (string.IsNullOrWhiteSpace(mismatch)
                ? ""
                : $" Cached profile mismatch: {mismatch}"));
        var metadata = GameMetadataReader.Read(gameRoot, exe);
        var scanned = PeScanner.Scan(image, metadata);
        if (saveCandidate)
        {
            store.SaveLocal(scanned);
            Console.WriteLine(
                $"Candidate profile saved: {scanned.Sha256[..16]}...");
        }
        return new ProfileContext(gameRoot, scanned, Validated: true);
    }

    private static int LaunchCandidateAndVerify(
        string gameRoot,
        BuildProfile profile,
        ProfileStore store,
        bool quickstart)
    {
        Console.WriteLine();
        Console.WriteLine(
            "Candidate mode is READ-ONLY. Start or load a campaign and " +
            "unpause until at least one full in-game day passes.");
        Console.WriteLine("The manager will promote the profile after the game exits.");
        var launch = LaunchGame(gameRoot, quickstart);
        Console.WriteLine("Waiting for Hearts of Iron IV to exit...");
        launch.WaitForExit();
        return VerifyCandidate(gameRoot, profile, store) ? 0 : 2;
    }

    private static bool VerifyCandidate(
        string gameRoot, BuildProfile profile, ProfileStore store)
    {
        var logPath = Path.Combine(
            gameRoot, "hoi4_real_calendar_probe.log");
        var verification = ProbeLogAnalyzer.Analyze(
            logPath, profile, out var message);
        Console.WriteLine("Runtime verification: " + message);
        if (verification is null) return false;

        profile.Status = "verified";
        profile.Verification = verification;
        var saved = store.SaveLocal(profile);
        store.WriteActiveProfile(gameRoot, profile);
        File.WriteAllText(
            Path.Combine(gameRoot, "hoirc_enable_leap.flag"),
            "dynamic-profile-v1\n",
            new System.Text.ASCIIEncoding());
        Console.WriteLine(
            "Profile promoted to VERIFIED. Leap-calendar writes are now enabled.");
        Console.WriteLine($"Verified profile: {saved}");
        return true;
    }

    private static Process LaunchGame(string gameRoot, bool quickstart)
    {
        if (Process.GetProcessesByName("hoi4").Length > 0)
        {
            throw new ManagerException(
                "Hearts of Iron IV is already running.");
        }
        var info = new ProcessStartInfo(Path.Combine(gameRoot, "hoi4.exe"))
        {
            WorkingDirectory = gameRoot,
            UseShellExecute = false,
        };
        if (quickstart)
        {
            info.ArgumentList.Add("-quickstart");
            info.ArgumentList.Add("-start_tag=GER");
            info.ArgumentList.Add("-hands_off");
            info.ArgumentList.Add("-debug");
        }
        return Process.Start(info)
            ?? throw new ManagerException("Unable to start hoi4.exe.");
    }

    private static void PrintProfile(BuildProfile profile, bool validated)
    {
        Console.WriteLine($"Version: {profile.Version}");
        Console.WriteLine($"SHA-256: {profile.Sha256}");
        Console.WriteLine($"Profile status: {profile.Status}");
        Console.WriteLine(
            $"CHourlyTick: 0x{profile.HourlyTickRva:X08}, " +
            $"patch={profile.PatchLength}");
        Console.WriteLine(
            $"Getters: day=0x{profile.DayGetterRva:X08}, " +
            $"month=0x{profile.MonthGetterRva:X08}");
        Console.WriteLine(
            $"Date offsets: object=0x{profile.DateObjectOffset:X}, " +
            $"year=0x{profile.YearOffset:X}, month=0x{profile.MonthOffset:X}, " +
            $"day=0x{profile.DayOffset:X}");
        Console.WriteLine(
            $"Static verification: {(validated ? "passed" : "not available")}");
    }

    private static Options ParseOptions(string[] args)
    {
        var options = new Options();
        var positional = new List<string>();
        for (var i = 0; i < args.Length; ++i)
        {
            var argument = args[i];
            string NextValue()
            {
                if (i + 1 >= args.Length)
                    throw new ManagerException(
                        $"Missing value after {argument}");
                return args[++i];
            }
            switch (argument)
            {
                case "--game": options.Game = NextValue(); break;
                case "--exe": options.ExePath = NextValue(); break;
                case "--repo": options.Repository = NextValue(); break;
                case "--store": options.Store = NextValue(); break;
                case "--no-launch": options.NoLaunch = true; break;
                case "--force": options.Force = true; break;
                case "--quickstart": options.Quickstart = true; break;
                case "-h":
                case "--help": options.Command = "help"; break;
                default:
                    if (argument.StartsWith('-'))
                        throw new ManagerException(
                            $"Unknown option: {argument}");
                    positional.Add(argument);
                    break;
            }
        }
        if (options.Command == "help") return options;
        options.Command = positional.Count > 0 ?
            positional[0].ToLowerInvariant() : "manage";
        if (positional.Count > 1)
            throw new ManagerException(
                "Only one command may be specified.");
        return options;
    }

    private static int ShowHelp()
    {
        Console.WriteLine(
            $"""
            HOI4 Real Calendar Engine - offline profile manager {ToolVersion}

            Usage:
              hoirc_manager manage [--game PATH] [--no-launch] [--force]
              hoirc_manager install [--game PATH] [--force]
              hoirc_manager status [--game PATH]
              hoirc_manager scan [--game PATH] [--exe PATH]
              hoirc_manager verify [--game PATH]
              hoirc_manager restore [--game PATH]

            Options:
              --game PATH   HOI4 game directory or hoi4.exe
              --exe PATH    scan a specific executable without installing it
              --repo PATH   repository/build directory
              --store PATH  local persistent profile directory
              --no-launch   install only
              --force       back up an unrelated version.dll before install
              --quickstart  launch a no-interaction Germany 1936 test campaign

            The manager uses no network access. Verified profiles are reused.
            Unknown builds are scanned offline and stored as read-only
            candidates. A candidate is promoted only after at least 24 valid
            hourly samples including a day rollover are observed.
            """);
        return 0;
    }

    private sealed class Options
    {
        public string Command { get; set; } = "manage";
        public string? Game { get; set; }
        public string? ExePath { get; set; }
        public string? Repository { get; set; }
        public string? Store { get; set; }
        public bool NoLaunch { get; set; }
        public bool Force { get; set; }
        public bool Quickstart { get; set; }
    }

    private sealed record ProfileContext(
        string GameRoot, BuildProfile Profile, bool Validated);
}
