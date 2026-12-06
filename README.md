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

**Requires Azimuth 1.0.4 on Windows.** The full download includes TrackLoader and the custom FH2 Mod Platform 2.9.1 build. Play offline.

1. Close the game and download the full Top Gear package from [Releases](https://github.com/suderek22/FH2_TopGearDLC/releases).
2. Extract it into the folder containing `azimuth.exe` and merge the included `fh2-mods` folder. If upgrading, replace the included platform DLLs together and keep only one TrackLoader variant enabled.
3. Start the game in mainland free roam. Open **DLC → Tracks** and select **Dunsfold Aerodrome**.
4. To leave Dunsfold, choose **Return to mainland**. You'll arrive at the Airport.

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

## Contributing to the 0.7.5 hotfix

The `0.7.5-hotfix` branch contains the current Power Lap runtime, its deferred
startup/custom-car compatibility baseline, the championship cinematic fix,
and optional `0.7.5-probe4` diagnostics. The cinematic fix prevents the zone
10065 wait; it does **not** force a normal ending on saves whose current
championship is complete.

Use the same sibling SDK layout as the normal build: `FH2-Mod-Platform`,
`FH2-Mod-Platform-TrackLoader-2.9.0`, and `CarPackStudio` supply the referenced
headers. With MSVC Build Tools installed, run:

```powershell
.\build-probe.bat
python -m unittest discover -s events -p test_rewards_scene.py -v
python events\build_championship_patch.py --release "<full-0.7.5-package.zip>" --cinematics-archive "<Mount>\media\Cinematics.zip"
```

The probe DLL is `bin\TrackLoader-probe.dll`; the assembler creates the complete
patch ZIP, catalog/manifest updates, installation instructions, and checksum.
The release ZIP and game archive are local inputs, not committed game assets.
For full race-asset generation, `events\build_power_lap_race_assets.py` also
requires `--cinematics-archive`; it retains the existing extracted track-source
requirements. Input paths are supplied explicitly, not tied to a developer's machine.
The full staging script also takes `--stock-database` and `--map-profiles`
for its read-only validation inputs; do not upload those local files.

Native regression fixtures are in `tests\test_power_lap.cpp`,
`tests\test_race_probe.cpp`, and `tests\test_deferred_startup.cpp`. Compile with
C++17 and the same SDK headers. The startup fixture also links
`track_info_overlay.cpp` and takes `armed` or `disarmed`; use
`TRACKLOADER_PLAYER_PROBE` and `TRACKLOADER_STANDALONE` for its probe build.
Normal `build.bat` builds remain version 0.7.5 without the player diagnostics.

Before sharing logs, review PC paths and other personal details. Do not commit
player logs, saves, built DLLs, release archives, or stock game assets.

## Project notes

Made by **suderek**. If you run into a problem, include your TrackLoader and Azimuth versions and the relevant `fh2-mods/platform.log` when opening a GitHub issue.

[Technical notes](TECHNICAL_INFO.MD) · [Development history](README.txt)
