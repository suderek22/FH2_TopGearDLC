# Dunsfold Aerodrome for Forza Horizon 2

**Drive the Top Gear test track in Forza Horizon 2 on PC.** Take a familiar car around Dunsfold, explore the runway and service roads, then head back to the mainland through the in-game Tracks browser.

[Download from GitHub Releases](https://github.com/suderek22/FH2_TopGearDLC/releases/latest) · [Report an issue](https://github.com/suderek22/FH2_TopGearDLC/issues)

## What you can do

- Explore Dunsfold Aerodrome in free roam.
- Follow the circuit on the HUD minimap or explore the airfield on the aerial pause map.
- Open **Buy Cars** at the Autoshow and return to Dunsfold.
- Open the native **Garage** at Dunsfold and preview cars at the helipad.
- See selected trees, paved surfaces, and buildings in cockpit mirrors.

## Install and drive

**Requires Azimuth 1.0.4 on Windows.** The 0.7.7 patch updates an existing full Top Gear installation with TrackLoader and the custom FH2 Mod Platform 2.10.0 build. Play offline.

1. Close the game and download the full Top Gear package from [Releases](https://github.com/suderek22/FH2_TopGearDLC/releases).
2. Extract the full package, then the 0.7.7 patch, into the folder containing `azimuth.exe` and merge the included `fh2-mods` folder. Replace the included files and keep only one TrackLoader variant enabled.
3. Start the game in mainland free roam. Open **DLC → TRACKS** and select **Dunsfold Aerodrome**.
4. To leave Dunsfold, choose **RETURN TO MAINLAND**. You'll arrive at the Airport.

## What's new in 0.7.7

TrackLoader now provides **MODS → YOUR MODS → TrackLoader →
Track travel**. Select a custom track and close the menus to start travel;
from a custom track, select the Airport row to return. This row-based menu
does not need the custom platform's dedicated browser. It requires the
track runtime to be ready and settled free roam, just like the browser.

The custom browser platform is based on upstream FH2 Mod Platform `v2.10.0`.
To reproduce its source, check out that tag and apply
`native_track_browser_210.patch` with `git apply`. Build the platform with its
normal CMake toolchain. Azimuth 1.0.4 loads `DWrite.dll`; if distributing
`d3dcompiler_47.dll` as well, use the matching build. The featured browser
API is a custom extension, not part of the standard API 14. The fallback
travel menu also works with the standard platform.

## What's new in 0.7.6

- Fixed a Power Lap post-race freeze on saves with a completed current championship.
- Widened Power Lap checkpoints and aligned checkpoint 10's right flare with checkpoint 11.
- Added opt-in race diagnostics: set `[Debug] PROBES=1` in `fh2-mods\TrackLoader.ini` and restart. Diagnostics are off by default; review logs before sharing.

The fix does not change the event type. Depending on the save, the game may
still show the player's championship results after Power Lap.

**Contributor:** [Trinculo54](https://github.com/Trinculo54) created the championship rewards scene patch.

On some installations, a second game launch is needed after installation for
track logos and travel to work.

## What's new in 0.7.5

- Added the Power Lap race with one opponent: the Astra VXR, named Stig.
- The race's cinematic, AI-route and post-race files are now installed automatically by TrackLoader.
- Kept the configured time frozen after the race returns to Dunsfold free roam.
- Added the "DUNSFOLD AERODROME" label to the pause-map background.
- Retained the 0.7.4 garage, markers, browser localization, save behavior, runway and helipad fixes.

## 0.7.4 release notes

- Added the Dunsfold Garage and matching HUD and world map markers.
- Fixed airport sign placement and destructibility, runway lights, and the helipad concrete material.
- Enabled native saving during custom-track visits by default. These saves resume at the mainland Airport.
- Localized the Tracks browser to all in-game languages.
- Added an opt-in debug setting to disable off-route resets during custom-track visits.

## Optional: TheLapBoard

The full package includes [TheLapBoard 0.1.1](https://github.com/suderek22/FH2-TheLapBoard) as an optional mod. To enable it, close the game and copy `Optional\TheLapBoard\TheLapBoard.dll` into `fh2-mods`. Power Lap uploads are on by default and submit lap data and your in-game nickname to the public leaderboard; see the included TheLapBoard README for details and how to disable uploads.

## Contributing to the 0.7.5 hotfix

The `0.7.5-hotfix` branch contains the current Power Lap runtime, its deferred
startup/custom-car compatibility baseline, the championship cinematic fix,
and opt-in race diagnostics. The cinematic fix prevents the zone
10065 wait; it does **not** force a normal ending on saves whose current
championship is complete.

Use the same sibling SDK layout as the normal build: `FH2-Mod-Platform`,
`FH2-Mod-Platform-TrackLoader-2.9.0`, and `CarPackStudio` supply the referenced
headers. With MSVC Build Tools installed, run:

```powershell
.\build.bat
python -m unittest discover -s events -p test_rewards_scene.py -v
```

The standalone DLL is `bin\TrackLoader.dll`. The historical probe4 patch
assembler requires a matching 0.7.5-probe4 DLL, not the 0.7.6 build.
The release ZIP and game archive are local inputs, not committed game assets.
For full race-asset generation, `events\build_power_lap_race_assets.py` also
requires `--cinematics-archive`; it retains the existing extracted track-source
requirements. Input paths are supplied explicitly, not tied to a developer's machine.
The full staging script also takes `--stock-database` and `--map-profiles`
for its read-only validation inputs; do not upload those local files.

Native regression fixtures are in `tests\test_power_lap.cpp`,
`tests\test_race_probe.cpp`, and `tests\test_deferred_startup.cpp`. Compile with
C++17 and the same SDK headers. The startup fixture also links
`track_info_overlay.cpp` and takes `armed`, `disarmed`, or `probes`; use
`TRACKLOADER_PLAYER_PROBE` and `TRACKLOADER_STANDALONE` for its probe build.
`build.bat` includes the diagnostic code but leaves it inactive unless
`[Debug] PROBES=1` is set and the game is restarted. Set
`TRACKLOADER_PLATFORM_SDK` to the custom platform SDK include directory if it is
not at the documented sibling location.

Before sharing logs, review PC paths and other personal details. Do not commit
player logs, saves, built DLLs, release archives, or stock game assets.

## Project notes

Made by **suderek**. If you run into a problem, include your TrackLoader and Azimuth versions and the relevant `fh2-mods/platform.log` when opening a GitHub issue.

[Changelog](CHANGELOG.md) · [Technical notes](TECHNICAL_INFO.MD) · [Development history](README.txt)
