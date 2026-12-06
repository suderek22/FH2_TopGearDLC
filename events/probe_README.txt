TrackLoader 0.7.5-probe4 - verified championship scene patch
=========================================================

PATCH ONLY: install over the full Dunsfold/TrackLoader 0.7.5 package.
Can also replace earlier probes. This is not a standalone track installer.

The supplied rewards-championship.patch was checked against commit 471c0b6.
Our existing rewards builder produces byte-identical output to that patch
for BOTH scenes. Probe4 packages this verified implementation, retaining
probe3's read-only rewards-selection diagnostics.

The route 5075 championship scene has SpecificRouteID="" instead of 10065.
Its 30 AnimatedModels and 60 dependent timeline tracks are removed.
The remaining objects, ChampionshipUIPanel001, bookmarks and loops are kept.
Normal rewards remain byte-identical to the original full 0.7.5 release.
The DLL allowlist, media catalog, report and manifest hash include the new
championship scene. All media/config payloads are unchanged from probe2/3.

IMPORTANT: this fixes the cinematic readiness hang, NOT rewards selection.
On affected saves, the game may still show championship-final results and
championships remaining. Event type, championship progress and save behavior
are unchanged. We are not substituting the normal scene under the championship
filename, because the championship flow needs its own UI/bookmarks/loops.

INSTALL
1. Close the game and Azimuth.
2. Back up TrackLoader.dll and CustomTracks\TopGear's track.ini,
   media\media.catalog and media\media.json OUTSIDE fh2-mods.
   Do not leave backup DLLs in fh2-mods: those would be loaded too.
3. Merge the package's fh2-mods into your installation's fh2-mods,
   replacing matching files without deleting the existing track pack.
   Install the WHOLE patch, not just its DLL.
4. If you customized track.ini, retain your values and update ONLY
   [Media] CatalogSha256 to the value from the supplied track.ini.
5. No manual Mount installation is needed.
6. Verify TrackLoader 0.7.5-probe4 in the platform log.

RETEST
Complete Power Lap on the affected save with its finished current championship.
Continue through rewards and verify return to Dunsfold free roam.
Repeat sign-up and finish again. If available, compare with a save that has an
unfinished championship, without deliberately changing your normal save.
Send the complete fh2-mods\platform-logs\platform-*.log and describe which
attempts showed championship versus normal results.

Expected championship readiness:
  RouteSpecific\5075\PostRace_Rewards_Championship_01.xml
  requested_zones=[] ready=1
The retained diagnostics log "rewards selector", "championship comparison"
and "championship decision", bounded to 64 observations per setup.
Rejected hooks/unreadable inputs are explicitly logged. No account identifiers
or save contents are dumped; normal platform logs may contain PC paths.

ROLL BACK
Close the game/Azimuth and restore the backed-up DLL and metadata files.
If restoring full 0.7.5 or probe1, remove only the added route 5075
PostRace_Rewards_Championship_01.xml from the track pack. If restoring
probe2/3, keep that XML: its contents are unchanged.
