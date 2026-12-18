# HOI4 Real Calendar Engine

[中文](README.md) | English

> **Status: experimental research prototype.** This project uses undocumented
> Windows and HOI4 internals. It is not an official HOI4 mod and is not
> production-ready. Back up saves and use a disposable test campaign.

HOI4 Real Calendar Engine is a Windows x64 research project that studies and
experimentally replaces Hearts of Iron IV's fixed 365-day calendar with a
proleptic Gregorian calendar. The current implementation loads a native probe
through a local `version.dll` proxy, hooks `CHourlyTick`, and synchronizes the
game's derived date cache.

This is **not** a regular mod that appears in a Paradox Launcher playset. It does
not edit `hoi4.exe` or any mod file. It adds runtime files to the game directory
and patches selected engine functions in process memory.

## Current status

| Area | Status |
|---|---|
| `version.dll` proxy | Working on the verified build |
| `CHourlyTick` hook | Runtime verified |
| Fixed 365-day date decoding | Runtime verified |
| Continuous hourly progression | Verified |
| Leap day and leap-year carry | Experimental, verified for 1936 |
| Arbitrary campaign start years | Campaign-anchored implementation |
| Save/load, UI, script, AI coverage | Not guaranteed |
| Multiplayer compatibility | Not guaranteed |
| Ironman/achievement compatibility | Not guaranteed |

See [docs/RUNTIME_VERIFIED_CALENDAR.md](docs/RUNTIME_VERIFIED_CALENDAR.md) for
observed evidence and [runtime_probe/README.md](runtime_probe/README.md) for
probe-specific notes.

## Supported build

The built-in profiles and legacy fixed-build launcher fail closed on other
executables. The new offline manager can scan an unknown build, store a
read-only candidate profile, and promote it only after continuous runtime
validation.

| Item | Verified value |
|---|---|
| Platform | Windows x64, Steam version |
| Game | Operation Postern v1.20.2.1.0f3f |
| `hoi4.exe` size | `56,600,184` bytes |
| SHA-256 | `D4584FDAF6593CA08696715C8FB773A87BDE28727C92B6B7F796C9B01AAB16FE` |
| PE checksum | `0x036093BA` |
| PE image size | `0x038B5000` |

Updating HOI4 can change function addresses and invalidate the probe.

## User quick start

### Requirements

- Windows 10 or Windows 11, x64
- Steam installation of Hearts of Iron IV
- The game must be closed while installing or removing the probe

### Automatic detection and persistent profiles (recommended)

Double-click:

```text
manage-hoi4-real-calendar.bat
```

The offline manager computes the current executable fingerprint, reuses
verified profiles, and scans unknown hotfixes using local PE and machine-code
analysis. An unknown build becomes a read-only `candidate`; it is promoted to
`verified` only after at least 24 runtime samples including a day rollover pass.
See [manager/README.md](manager/README.md) for commands, storage, and safety
boundaries.

### Legacy fixed-build launcher

`play-hoi4-real-calendar.bat` remains available for the compiled default build.
It does not scan unknown hashes and still fails closed after an unsupported
update.

For a non-default Steam library:

```powershell
.\play-hoi4-real-calendar.bat -GamePath "D:\Steam\steamapps\common\Hearts of Iron IV"
```

Check the environment without installing or launching:

```powershell
.\runtime_probe\play.ps1 -CheckOnly
```

### Restore vanilla behavior

Double-click:

```text
switch-to-vanilla.bat
```

This removes the local proxy and probe DLL, clears experimental flags, and
returns the game installation to normal Steam launching.

Running HOI4 from Steam after enabling the probe still uses the probe. Steam
launching does not bypass a `version.dll` already installed in the game folder.

## Runtime files

Installed into the HOI4 root directory:

```text
version.dll
plugins\hoi4_real_calendar_probe.dll
.hoirc\install.json
.hoirc\version.dll.original        # only when a third-party DLL was backed up
hoirc_enable_leap.flag
hoi4_real_calendar_probe.log
```

The scripts do not modify `.mod` files, mod contents, or save files. They can
still affect dates produced while a campaign is running.

## Compatibility

The hook operates below data and script mods, so ordinary mods and complete
conversions are generally independent of the probe at load time. Compatibility
inside every date consumer is not guaranteed.

Known limitations:

- Not every inline 365-day calculation has been audited.
- Save/load recovery, UI widgets, script comparisons, AI paths, and all complete
  conversions still need coverage testing.
- Other native DLL hooks or another `version.dll` proxy can conflict.
- Multiplayer requires every participant to use exactly the same game build,
  DLLs, and calendar state.
- Ironman and achievements are not supported or guaranteed.
  Remove obsolete toolpacks or utilities that target older HOI4 versions.

Use the probe for personal single-player experimentation only unless you have
performed the relevant compatibility work.

## Logs and basic verification

The probe log is written here:

```text
<HOI4 root>\hoi4_real_calendar_probe.log
```

Useful markers:

```text
probe_version=7
hourly_hook_installed
experimental_leap_deferred_until_first_tick
experimental_leap_installed_after_first_tick
leap_anchor_set
leap_cache_match=1
```

Analyze a log:

```powershell
.\runtime_probe\analyze_log.ps1 `
  -LogPath "D:\Steam\steamapps\common\Hearts of Iron IV\hoi4_real_calendar_probe.log"
```

## Building

### Requirements

- Windows x64
- CMake 3.16 or newer
- Ninja
- MinGW-w64 or MSVC with C++20 support

### Root project and tests

```powershell
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

### Runtime probe

```powershell
cmake -S runtime_probe -B runtime_probe/build -G Ninja
cmake --build runtime_probe/build
```

Outputs:

```text
runtime_probe\build\version.dll
runtime_probe\build\hoi4_real_calendar_probe.dll
```

## Repository layout

| Path | Purpose |
|---|---|
| `src/` | Calendar arithmetic, engine encoding, and probe support |
| `runtime_probe/` | Version proxy, native hook DLL, install/uninstall scripts |
| `tests/` | Calendar and encoding tests |
| `tools/` | Offline PE and process diagnostics |
| `docs/` | Reverse-engineering evidence and design notes |
| `build.bat` | Clean build and test helper |
| `play-hoi4-real-calendar.bat` | Install and launch helper |
| `switch-to-vanilla.bat` | Restore normal Steam launch behavior |

Generated build directories, local logs, and the very large
`docs/full_disasm.txt` are intentionally excluded from source control.

## Design notes

The engine stores an absolute year plus a fixed 365-day day-of-year as an hour
count with a 5000-year signed-division bias. The experimental mapping uses the
first valid date seen in the current campaign as an anchor instead of assuming
1936 for every scenario. Before an anchor exists, date getters preserve the
engine's absolute year.

To reduce startup interference with large conversions, paused-memory scanning
is disabled by default and date-getter hooks are installed after the first
simulation tick.

## Troubleshooting

### “Unsupported hoi4.exe”

The executable does not match the verified SHA-256. Do not bypass the check
unless you update and revalidate every RVA, signature, and offset.

### The game freezes or crashes during loading

1. Run `switch-to-vanilla.bat`.
2. Create a clean launcher playset containing only the target total conversion.
3. Remove old toolpacks and utilities marked unsubscribed or built for older
   game versions.
4. Re-enable the calendar probe and test a new campaign.
5. Include the probe log and the newest crash directory when reporting an issue.

### Another `version.dll` already exists

Do not overwrite it blindly. Integrate the probe with the existing DLL loader,
or back up the DLL before using the installer's explicit force option.

## Contributing

Issues and pull requests are welcome. A useful compatibility report should
include:

- HOI4 version and `hoi4.exe` SHA-256
- active playset and exact mod versions
- whether the probe was active
- `hoi4_real_calendar_probe.log`
- newest `crashes\hoi4_*` directory
- reproduction steps and expected date behavior

Do not commit game executables, extracted proprietary assets, save files, crash
dumps, personal paths, or generated disassembly dumps.

## Roadmap

- Audit all date conversion and inline 365-day paths.
- Verify save write and load recovery.
- Cover UI, script, AI, and complete-conversion date consumers.
- Harden hook coexistence and signature detection.
- Build a compatibility and regression test matrix.

## Disclaimer

This project is unofficial and is not affiliated with or endorsed by Paradox
Interactive or the developers of Hearts of Iron IV. It uses undocumented
internals and may break without notice. The repository does not grant rights to
redistribute game files or third-party mod assets.

## License

No license has been declared in this repository yet. Add an explicit
open-source license, such as MIT, GPL-3.0, or another suitable license, before
public release. Without a `LICENSE` file, default copyright restrictions apply.
