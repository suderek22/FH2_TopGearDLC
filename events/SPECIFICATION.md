# TOP GEAR POWER LAP

**DUNSFOLD AERODROME** · Solo circuit · One full lap

![Top-down Dunsfold checkpoint map with 20 numbered course gates, the separate start/finish gate, and the sign-up marker](checkpoint-map.png)

The preview projects the current 0.7.5 map's packed collision geometry into world X/Z coordinates. The turquoise line follows the authored circuit. Numbered gold lines mark the proposed checkpoint gates. The two parts of the crossover carry different checkpoint numbers and are driven in lap order.

## 0.7.8 solo event: work in progress

The requested second event uses the existing 5075 start and checkpoints, with
a parked Lamborghini Huracan at approximately X 283.04, Y 0.23, Z 220.75 as
its activation. It must not change the existing Stig race.

The new registration uses race 90751, TrackId 10076, and a copy of route 5075
as route 5076. It requests one lap and zero AI, and defines an EventCars row
for the 2014 Huracan (car 2164). The existing Dunsfold Bucket List slot is
updated to spawn car 2164 at X 283.04, Y 0.23, Z 220.75. Its activation flow is
redirected to the solo-event signup flow only while the settled map is
Dunsfold; the event's race options are then loaded on their own race entity.
This replaces the experimental separate trigger and marker. The native grid
override remains scoped to race 90751 plus track 10076/route 5076; the
original race remains scoped to 90750 plus 10075/5075.

`stage_power_lap.py` accepts a complete Top Gear package through
`--source-package` and an isolated destination through `--output`; its
`--map-profiles` and `--stock-database` inputs remain required. This supports
staging from the unchanged 0.7.6 map assets without installing over the game.

The redirect is gated by the native `bucket_list_activation.root` flow and
settled Dunsfold. The staged registration asserts that the custom track has
exactly one Bucket List challenge row (challenge 77 / slot 63). This makes the
handoff specific to the current custom Dunsfold registration, but the
activation, parked-car spawn, race start and return still need in-game
verification.

The per-event activation-flow prototype waits for race options, then attempts
the EventCars selection using the stock unload/load/focus/position-restore
sequence before starting the native race group. A separate state machine waits
for the event's race-ready signal, `RaceQuit`, and `StartDriving` before
reloading the current garage car and restoring its position. This avoids
reacting to unrelated race exits when activation is cancelled. The custom
flow also retains the stock render and radio transitions. These transitions
have only been validated as generated XML, not in-game.

**Runtime preflight issue fixed; in-game test pending:** the stock
`race_flow.change_player_car_if_required` state exits immediately for
mainland tracks. Only its Island branch checks the race mode and invokes the
EventCars-backed car load. The custom Dunsfold track is mainland, so race 90751
will not select the Huracan through the stock path. The custom activation
reload is an experiment to invoke the EventCars setup directly on this event;
whether it works for an IronMan race on the mainland still needs an in-game
test. Stock IronMan examples use Island tracks.

The first 0.7.8 candidate displayed no custom tracks because runtime
preflight rejected its visit catalog: generated paths used forward slashes,
the runtime allowed at most six visit resources, and the solo event entity was
not in the lifecycle allowlist. Those checks now normalize generated paths to
backslashes, accept five through seven visit resources, and allow the
`solo_power_lap` entity. Synthetic catalog tests pass for both DLL variants,
including the seven-resource event catalog. This resolves the observed
catalog-publication blocker, but does not validate gameplay.

The corrected candidate is ready for user-led in-game verification. The native
launch hook substitutes the event signup flow for the slot's shared Bucket
List target, but the engine's acceptance of that substituted flow and the
slot's repeat-activation behavior have not been verified in game. Forced-car
selection/restoration and safe finish, quit, retry, and failed-activation
behavior also remain unverified.

**Travel test failures fixed; in-game test pending:** the second candidate
published its catalog but failed travel in three ways.

- The engine's flow compiler rejected the solo flow because its exits named
  states rather than sibling nodes ("solo_power_lap_enter_race: Node is used
  but not defined"). Activation is now a single sequential state; its race
  entry exits to sibling nodes (`prepare_race` or `prepare_for_freeroam`), and
  the prepare state's nodes run in sequence without exits. `build_visit.py` now
  rejects any exit target that is not a sibling node, `<node>.<entry>`,
  `.exit`, `.`, or a declared `.<exit>`, before the package is staged.
- Extra Options indexes `Mount\mediaoverride` file names once, at the game's
  first media read. Loose files first created after that point are invisible
  until restart (content updates to already indexed names, and runtime-mounted
  archives, are unaffected). The runtime records which catalog loose files
  were absent at startup. If one of them is published only after game code is
  ready, the track remains listed but not playable, with "Installed or updated
  while the game was running. Restart the game to travel."
- A travel entry that failed before launching any session (for example a
  rejected flow) kept the cooperation lease, which blocked the mainland pause
  menu for the rest of the session. The failure now releases the lease when
  no load, swap or restore has run and the settled map is still mainland 542.
  Saving remains held for that session.

The empty first travel click in that test was not received by the runtime
(no row selection was logged), so it is outside the Top Gear package.

## Current 0.7.5-rc5 candidate

The user confirmed rc4's changes worked and the Astra was selected, but the AI name was blank in race and results. The dedicated AI row now uses AIPlayers string reference `0x801dfffe`; a signature-guarded platform-chained lookup returns `Stig` only for that unused table/key. Synthetic native and asset tests pass; **the name still needs in-game confirmation**. The previously confirmed race, marker, camera, grid and checkpoint assets are unchanged.

## 0.7.5-rc4 candidate

rc4 retains rc3's one-opponent fix and 20 course gates plus finish. Checkpoint 9 is now 44.5 m, matching gate 10. The first two grid centers are 3.5 m behind the painted line; the remaining pairs sit at 9 m increments. The sign's spatial trigger is enabled to match the working garage; its separate 12 m race trigger is retained. The opening camera is near checkpoint 8 looking toward start/finish and moves 1.5 m over five seconds; the title panel follows it. A race-specific AIPlayers/AnthemEventParticipants registration requests the special driver Stig in car 1490 (Astra VXR). Build, synthetic native tests, SQL checks, catalog tests and deployment hashes pass; **marker, heading, camera, driver/car, grid and checkpoint behavior all need in-game confirmation**.

## 0.7.5-rc3 candidate

- One lap, player plus one Drivatar. rc2's count fix and repeated sign-up were confirmed by the user; rc3 retains that lifecycle and grid.
- Removed old checkpoint 15 (source point 979). The route now has 20 course gates and a separate ordered finish gate, 257 locators and twelve unchanged staggered grid slots.
- Old gates 10/18/19 become new gates 10/17/18. Their widths are 44.5/44.5/44.8 m, with asymmetric endpoints following the measured runway edges rather than centering a wide gate on the racing line. Old 2/13/14 remain 14 m by user clarification. Other gates and all waypoints/grid/finish/parking transforms are preserved.
- The race sign uses the stock circuit badge and an enabled native map provider. Its separate duplicate provider is removed, with the half-size map/minimap profile retained. The post-race group is generated from the same static group plus its verified free-roam startup.
- The route-specific opening cinematic uses the start-grid coordinate space instead of mainland coordinates. Its camera looks down toward the track; the title panel follows it. Eight incompatible opening-camera/target animation tracks are removed. Later car-relative shots and title-panel events are unchanged.
- Native Panel1Title normally displays the race format, explaining "CIRCUIT RACE". A signature-guarded rc3 setter substitutes track 10075's registered ShortDisplayNameAllCaps, using the game's own database and UI-string conversion routines. It is enabled only after matching Power Lap's career AI builder on settled Dunsfold, and cleared on other career builds or post-race return. Secondary native details are retained.
- [rc3 staged package](staged-rc3/), [asset tests](../test_power_lap_assets.py) and [native tests](runtime-test/test_power_lap.cpp) are built/tested and installed. **Live checks remain:** near/distant icons, title fit, camera framing, revised checkpoint crossings, one-opponent grid, finish and repeat sign-up.

The following sections preserve the earlier proposals and test history; their original counts and pending statuses do not supersede the current candidate above.

## Original event rules

| Setting | First test |
|---|---|
| Event name | TOP GEAR POWER LAP |
| Location | DUNSFOLD AERODROME |
| Mode | Native lap race |
| Laps | 1 |
| Grid | Default, one player slot |
| AI and Drivatars | 0 AI, 0 Drivatars |
| Car class and division | Any |
| Stock cars only | Off |
| Weather and time of day | Current |
| Circuit direction | From spawn toward decreasing X |

## Sign-up, start, and finish

- The sign-up trigger is centered at **X 194, Y 0.083, Z 224**, with a provisional 12 m radius. The world-map pin, minimap icon, and 3D sign-up prompt should refer to this location. The current entity binds the map position and AR transform. The dedicated minimap icon and visible prompt text still need live confirmation.
- The player grid uses the existing spawn **X 283.593, Y 0.381, Z 195.880** and its facing. The finish uses the same X/Z at pavement height, about **Y −0.102**.
- The route uses the closed Dunsfold circuit. Drive gates **1–33** in order, then cross the finish line. The first gate is downtrack of spawn. The final gate is on the approach back to spawn.
- The provisional gates span 14 m. Their center and endpoints follow the tangent of the authored route. Native FH2 checkpoint components should provide the flares, missed-checkpoint feedback, and finish effect. The crossover is the priority for checking width and order in-game.

## Build and verification

- [Route5075.nt](Route5075.nt) contains 244 locators, including one player slot, one finish line, and three locators per gate.
- [Registration SQL](registration.sql) registers event **90750**, race track **10075**, and route **5075** on Dunsfold media track **10000**. No participant rows are added. The race row uses one lap, zero AI, and the stock current-time and weather values. Car eligibility and grid behavior still need a native-flow test.
- The [arrival test build](staged-21-arrival-fix/TopGear/) keeps the runway paint, route, and race database registration. It uses the runway-paint build's free-roam entry flow and entity group verbatim. The experimental sign-up is disabled while native race initialization is investigated.
- First verify arrival and free roam in Dunsfold. Once sign-up is wired into the race lifecycle, verify the world-map and HUD icons, the 3D prompt, the solo grid, checkpoint flares and missed gates, finish results, and return to free roam.

The SQL was checked in a temporary in-memory copy of the game database. The staged map is an integration prototype awaiting an in-game run.

## Native registration test

The [native registration pack](staged-21-native-registration/TopGear/) registers the solo circuit in AnthemEvents and AnthemEventRaces with race mode 0. Its trigger is race_trigger_zone_rt5075, following the stock route-based naming convention. Dunsfold loads the trigger without creating a standalone career entity. The stock EventActivationsComponent controls discovery, which still needs a live test with the current career state. The earlier arrival-only build is the fallback.

## Sign-up marker test

The [marker test pack](staged-21-signup-marker/TopGear/) creates a generic circuit marker at the sign-up coordinates for both map profiles. In the previous test the stock event loader did not create an activation in Dunsfold free roam. The marker has no action while native race startup remains under investigation.

## Race start test

The [race start pack](staged-21-race-start/TopGear/) loads race options for Anthem race 90750 only on sign-up input and calls the native offline race bootstrap with the current car. Test arrival, then press the sign-up button at X 194, Z 224. Native start, checkpoints and exit still require live verification.

The [car setup test](staged-21-race-car-setup/TopGear/) clears active AI before sign-up and uses the native offline launcher with car loading enabled. This addresses the SetupScoreManager null write in the first sign-up test. Live verification is pending.

The [in-world start test](staged-21-in-world-start/TopGear/) keeps the current player car, prepares offline race options, and switches the lobby and render state before loading the native race group. This replaces the command-line launcher that stalled with car loading enabled. Live verification is pending.

The [native lobby start test](staged-21-native-lobby-start/TopGear/) moves the lobby transition into the existing sign-up flow and uses the stock no-car-reload launcher for the new entity. The previous custom entry target crashed in GameStateMachineComponent. Live verification is pending.

The [native sign-up flow test](staged-21-native-signup-flow/TopGear/) starts the stock in-world activation flow on input. It supplies the career race options and the two cutscene components used by that flow. The previous lobby-state test reached the same SetupScoreManager null write. Live verification is pending.

The [finish gate test](staged-21-finish-gate/TopGear/) keeps all 21 driven gates and adds the finish as the final ordered gate at the painted line already marked on the map. The sign's inherited garage marker is suppressed. Live testing found 11 AI despite the zero in the circuit row, and Continue left the simulation outside drivable free roam. These remain open.

The [stock-grid test](staged-21-stock-grid/) keeps the painted finish and moves pole 14 m behind it, repeats the finish waypoint at the lap boundary, and adds post-race parking. Its mediaoverride folder supplies the detailed race line and a route-specific rewards scene without the stock-only cinematic zone. The free-roam sat-nav road graph and results-to-free-roam entity handoff are separate and have not been changed in this test.

The [grid and sat-nav test](staged-21-grid-and-navi/TopGear/) registers one Drivatar, provides 12 staggered grid positions, and splits the existing road graph into 718 short connected roads with the original node positions and discovery hash. The existing route-specific racing line and rewards assets are required. Post-race return still uses the stock mainland entity group and needs a Dunsfold-only redirect.

The [map restoration test](staged-21-grid-map-restored/TopGear/) restores the previously working NAV asset byte for byte and retains the verified 12-position grid. The one-Drivatar database setting still produced a full field in game. Race sat-nav and the post-race entity group redirect remain open.

The runtime test registers map framing before diagnostics, permits the Power Lap map marker, applies one opponent to the live grid options for race 90750 on Dunsfold, and redirects the mainland free-roam entity request only while Dunsfold is the settled world. The test DLL is in runtime-test. Live verification is pending.

## 0.7.5-rc2 opponent-count correction

The current test target is **one Drivatar plus the player (two cars total)**, matching the latest registration SQL, not the original solo proposal above. The twelve authored grid transforms remain unchanged.

rc1 hooked game+0x7C8510, which is not the career options path used by this sign-up. The first rc2 attempt at general lobby preparation (game+0x993AF0) also missed this flow and still produced a full grid on two starts. Revised rc2 hooks the separate career AI participant builder at game+0x46E3F0, reached inside CareerRaceOptionsComponent's options builder after it applies career-size overrides. It identifies event race 90750, track 10075, route 5075 and settled world 10000, then sets the total grid and bucket maximum to two, opponents to one, and bucket count to one. Cached online profiles are capped at one without enabling disabled profiles. Native race flow, time, weather and car selection are retained.

The runtime reports entry identity before its guards, counts before and after AI preparation, and the size of the actual generated AI vector. Compilation and the focused synthetic native tests pass. In platform-20261202-225928-293676.log, the revised hook matched the race, retained total=2 / Drivatars=1 across preparation, and created exactly one AI participant. The user confirmed two cars total in game and subsequently confirmed repeated sign-up also worked.
