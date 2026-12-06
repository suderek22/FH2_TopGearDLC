# How a full race works in Forza Horizon 2, and the soft lock at the end

A write-up of how FH2 sets up and runs a race event on a world, from the prompt you drive into to free roam after
the rewards, and of the soft lock at the end of a race on a world the game didn't ship with. It comes from taking the
game's files and code apart while putting a circuit race on a ported Forza Motorsport 5 track.

Everything here is from the PC build (`forza_durango_release_final.exe`, 24 Nov 2015). It has been proven in game end
to end: a 13.6 km circuit with 7 Drivatars, sign-up, grid, 3-2-1, the lap, results, the rewards screen, and free roam
afterwards. Where something is a guess rather than proven, it says **(guess)**.

It's a companion to the write-up on how the AI finds its way (race lines, roads and lanes), which covers the `.owt`
race line in detail.

## The short answer

A race is mostly data. You need:

| Piece | Where | What it does |
|---|---|---|
| Database rows | `Tracks`, `AnthemEvents`, `AnthemEventRaces` | The route, the event and the race (laps, AI count, mode, time, weather) |
| A trigger zone | `race_trigger_zone_rt<route>` in a `triggers.tz` the game reads | Makes the game create the race's activation (the prompt and map icon) |
| The route file | `tracks\<world>\trackroutes\Route<route>.nt` | Grid, checkpoints, finish line, post-race parking |
| The race line | `OpenWorld\<world>\AITracks\Route<route>.owt` | The Drivatars' line (only needed with AI) |
| A gantry object (optional) | `START_LINE_<route>` in the world's `GameObjs.xml` | An anchor for the finish and rewards cameras; there is a fallback |

The game's own flow does the rest. On a new world, two things go wrong that don't on the stock ones:

1. **The rewards scene never starts** (the soft lock). The stock rewards cutscene waits for a cinematic streaming zone
   that only the mainland and Storm Island have. The fix is a route-specific copy of that cutscene that doesn't ask for
   the zone (section 6). Data only, no code.
2. **Free roam after the race comes back as the mainland's** on a custom world, because the game picks the free-roam
   entity group by "mainland or island" (section 7).

---

## 1. Database rows

Three rows, all added with `INSERT ... WHERE NOT EXISTS` (through the platform's `add_sql`, never by replacing the
database). We copied the Storm Island circuit route 641's rows and changed the ids and the fields below.

Pick ids nothing else uses. In the stock database the highest are: `Tracks.id` 1060, `AnthemEvents` 1007,
`AnthemEventRaces` 1005, route ids 9012. Other mods use 10000 and up.

### `Tracks`: the route row

| Field | Value | Why |
|---|---|---|
| `id` | your route row id | |
| `Route` | your route id | Names the files: `Route<id>.nt`, `Route<id>.owt`, the zone `race_trigger_zone_rt<id>` |
| `MediaTrack` | the world's own `Tracks.id` | The route preload only loads routes whose `MediaTrack` is the world being loaded (section 3) |
| `Length` | the lap in metres | Shown on the event card **(guess: and used for payouts)**; not used for lap counting |
| `RibbonConfiguration` | 0 | Circuit. 2, 3 and 4 count as point-to-point, which use a `FINISH_LINE_` gantry instead of `START_LINE_` |
| `UseCrossCountryAI` | 0 | 0 on every mainland route. Storm Island's 1 routes the AI over the road network, which a new circuit may not have |
| `StrayWarningDistance` / `StrayTeleportDistance` | 150 / 200 (stock) | How far off the route before the warning and the reset |

### `AnthemEvents`: the event

| Field | Value | Why |
|---|---|---|
| `EventType` | 0 | The normal campaign flow |
| `CareerStage` | 1 | A mainland event; 3 is Storm Island. It decides which career the result goes into |
| `CampaignId` | 0 | Not part of a championship (as stock event 559). Championship races are hidden outside their championship |

### `AnthemEventRaces`: the race

| Field | Value | Why |
|---|---|---|
| `TrackId` | your route row id | |
| `NumberOfAIDrivers` | 0-11 | 0 is a solo race |
| `NumLaps` | 1 or more | |
| `RaceModeId` | 0 | `LapsRace`, the mainland's road circuit race. Route 641's 32 is `RallyX`, Storm Island's off-road scramble: copy its row and the event shows as a scramble |
| `CustomWeather` | 0 | Keeps the weather the player has. 768 of the 790 stock races set their own |
| `TimeOfDayStart` / `TimeOfDayEnd` | -1 / -1 | Keeps the hour the player arrives at instead of jumping to a set time. The race flow still stops the clock for the race |

After the guarded `INSERT`, repeat the values you want to tune as an `UPDATE`. Otherwise a player who already has the
row from an older version of your mod keeps the old values, because the `INSERT` does nothing the second time.

### Names without string-table edits

A string reference in the database carries its table's id, so a row can point at another table's string. FH2's tables
still hold the FM-era track names, so we pointed the route's names at an old FM `Tracks` row's strings and the event's
name at an `Environments` string, and they showed correctly in the prompt, the intro and the map. Copied rows keep
their source's names until you do this (ours said "Temple Brawl" at first).

---

## 2. The trigger zone and the activation

You start a race by driving into a named trigger sphere. There is no other way in: the debug event launcher isn't in
the release exe.

- **The files.** At the first world load of a session, the game reads two hard-coded files into its trigger-zone
  manager: `media\tracks\anthem\TriggerZones\tz_race_activations\triggers.tz` and the same path under `Test03`
  (Storm Island). It never reads them again in that session.
- **The activation.** It then creates a `race_activation` entity for **every** race row whose zone
  `race_trigger_zone_rt<route>` exists in those files. There is no world filter here; it sets the event and race ids,
  the trigger zone name, the prompt position, fast travel, the map element and the car flow.
- **The size.** The activation resizes the zone to its own trigger radius, **200 m**, whatever the file says. Put the
  zone at least 200 m clear of anywhere the player appears (the spawn, the way back in), or the prompt pops up as
  they arrive. We put ours 600 m up the lap.
- **The format.** `triggers.tz` is UTF-8 with a BOM and CRLF line ends. Every stock zone is listed twice; we did the same
  for ours. A zone is a `<triggerzone type="sphere" name="race_trigger_zone_rt<route>" ...>` with a position, a size
  and three orientation rows.

So adding a race means serving a copy of one of those two files with your zone added. Because the file is read once
for the whole session, **your zone exists on every world**, at the same coordinates. That's what the next part is for.

### Visibility

Whether the activation shows (prompt, map icon) is decided separately, by `GetEventVisibility` (career in `rcx`, race
id in `edx`, returns 1 or 0). The game uses it to hide championship races outside their championship and the other
career location's races. It's re-asked when the career sends `refresh_event_visibility`.

We hooked it to answer 1 for our race on our world and 0 on every other world, and to pass every other race through
to the game's answer; on arriving at the world we send `career.refresh_event_visibility` so the change shows at once.
Without that, the race's zone would also be live at the same coordinates on the mainland. (Whether a mainland-stage,
non-championship race would show on a new world without the hook, we didn't test.)

---

## 3. The route file (`.nt`) and how it's loaded

`media\tracks\<world>\trackroutes\Route<route>.nt`, plain XML: a `<TrackLocators>` list of `<Locator Version='2'>`
entries, each a name and a 4x4 `SceneTransform` (rows: right, up, forward, position).

| Locator | What it is |
|---|---|
| `start_location_000`... | The grid, pole first; forward points up the track. Stock: 2 wide, staggered, about 10 m apart |
| `route_waypoint_000`... | Progress points along the route |
| `route_checkpoint_000`... with `_left` / `_right` | Checkpoint gates; stock gates are 20-32 m wide, wider than the road |
| `finish_line` | The start/finish line. On a stock circuit it's also waypoint 0 and the last waypoint |
| `end_position_000`... | Where the cars park after the finish, for the post-race cameras. Stock mainland: 21-31 m past the line, facing back |

The 3-2-1 countdown needs nothing else: its cutscene is anchored to the player's car. Laps and the finish come from
the checkpoints, not from any gantry. We used 137 waypoints about 100 m apart with a checkpoint every fourth one, on a
13.6 km lap; the game didn't mind the count (the stock maximum is 48).

**Loading.** Route files are preloaded when a world loads, and that preload is hard-coded to two worlds: the
mainland (track id 542) and Storm Island (549). For those it runs a query for every route with an event row whose
`Tracks.MediaTrack` is that world, and loads each `Route<id>.nt`. A route with no event row isn't loaded at all. On a
world with another id the preload doesn't run, so we hooked two instructions in it: for our world, the world check
takes Storm Island's branch, and that branch's query gets our world id instead of 549.
If your loader reuses one of the two stock world ids, giving your route row that `MediaTrack` should be enough
**(guess)**.

**The race line.** With AI, the race also loads `media\OpenWorld\<world>\AITracks\Route<route>.owt` when the race is
activated, and the race flow waits on `wait_for_ai_training` before the grid. With a good `.owt` that wait is short;
we never saw it hang. The other write-up covers the format and how to build one from FM5's `Track.geo`.

---

## 4. The gantry object (optional)

The race entity looks up a game object named `START_LINE_<route>` (or `FINISH_LINE_<route>` for point-to-point) in
the world's `ribbon_00\GameObjs.xml`. It's only a transform and a locator set (`rac_obj_startgantry.loc`: an origin and
confetti points), with no model: the gantry you see is separate, event-only geometry.

If it's missing, the finish cutscene is swapped for a fallback (`templates_races.xml` says so, and the code does it).
Every stock circuit has one, so we added one, but it turned out not to be the cause of the soft lock.

---

## 5. The race flow

From the game's state names, as logged during our race:

1. **Sign-up:** you drive into the zone, the prompt shows. `activation_flow` > `offline_race_entry_flow` >
   `race_sign_up_change_car`.
2. **Loading:** `car_loading_flow` > `load_ai_cars` > `assign_drivatar_liveries_and_tunes`, then the pre-race intro
   cutscene and the race menu.
3. **Grid and start:** `setup_grid_ordering`, `load_checkpoints`, `place_cars_on_grid` (the `start_location_` slots),
   `wait_for_streaming`, `wait_for_ai_training`, the countdown cutscene, `321_countdown`.
4. **Racing:** `race_flow` > `wait_for_end_condition` until the player finishes.
5. **Results:** `event_finished_flow` > `show_event_results` > the standings > `update_roadtrip_career` (the result is
   written to the career here).
6. **Rewards:** `rewards_flow` > `play_cutscene`, which is `wait_for_cutscene_cinematic_ready` then
   `play_cutscene_unsafe`, then `common_flow` (credits, XP, level bar, rivals, leaderboard panels) > fade out.
7. **Back to free roam:** `quit_race_entry` > `quit_race`, which reloads the free-roam entity group, then
   `start_driving`.

On a new world it ran fine up to step 6 and stopped there.

---

## 6. The soft lock at the end of the race, and the fix

### What you see

The race finishes, the results and standings show, then the camera sits down the straight while the player's car
keeps driving itself, forever. The state log stops at `wait_for_cutscene_cinematic_ready`. Adding the gantry object
and fixing the race mode didn't change it.

### Why

`wait_for_cutscene_cinematic_ready` has one way out, `onReady`, and no timeout. Its per-frame check fires it only when
the rewards cinematic is fully ready, which means two things:

1. every object in the scene says it's ready, and
2. every **cinematic streaming zone** the cinematic asks for is loaded.

The cinematic asks for its zones in its scene root's `SpecificRouteID` attribute. The stock rewards scene,
`Cinematics.zip` `Global\PostRace_Rewards_Complete_01.xml`, has `SpecificRouteID="10065"`.

Zone 10065 is a cinematic zone in the world's `.pvs`, holding the scene's 126 character models (the avatar, the two
rep girls and the wristband props). The mainland ships it (`tracks\anthem\extras\CinematicZoneSizes.txt` lists it) and
so does Storm Island. A new world's `.pvs` doesn't have it, so:

- the request for zone 10065 finds no such id in the world's zone map and is quietly dropped;
- the "zone loaded" event never comes, so the zone never counts as loaded;
- the check never passes, and the flow waits for ever.

Also, the world loader flags any world whose name contains "homespace" and the zone streamer skips its whole zone
block for those worlds, so a world loaded in a homespace slot can't stream cinematic zones at all.

Behind that sits a second blocker: the scene's 26 `AnimatedModel` objects are only "ready" once their model and
animation have loaded, and their models are what zone 10065 holds. So even with the zone check passed, those objects
would never be ready.

Why the pre-race intro still plays: its `SpecificRouteID` is `"10000"`, and the game skips id 10000 unless a flag is
set, so the intro waits on nothing.

### The fix (data only)

Before the stock file, the cutscene component looks for a **route-specific** copy:

```
media\Cinematics\Global\RouteSpecific\<route>\PostRace_Rewards_Complete_01.xml
```

and uses it if the file exists (it falls back to `Global\` otherwise). Storm Island's route 641 ships such a folder.

So we serve a copy of the stock rewards scene at that path for our route, with:

- `SpecificRouteID="10065"` changed to `SpecificRouteID=""`;
- the 26 `AnimatedModel` objects (all single-line, self-closing) removed;
- the 52 timeline `<Track path="SceneRoot.<model>....">` entries that animate them removed.

Everything else is kept: the cameras, the car recording that parks the player at `end_position_000`, the car proxies,
the 7 UI panels, the broadcast event, the 7 loop points (`Rewards_`, `XP_`, `XPLevelBar_`, `Rivals_`, `Leaderboard_`,
`XP_Champ_`, `Destination_LOOP_END`) and the 17 bookmarks. `common_flow` waits on those loop points afterwards, so they
must stay. The result is well-formed XML of about 88 KB; check that nothing left points at a removed object.

The file is UTF-8 with a BOM, like the original. We served it through the platform's file overrides (`set_file`), and
the game found it at the route-specific path.

**Result:** no soft lock. The rewards screen shows on the start straight with the Drivatars' cars beside you,
credits and XP count up, and free roam comes back. The only thing missing is the avatar and the rep girls handing over
the wristband, which couldn't be drawn on this world anyway.

**Same trap elsewhere:** `PostRace_Rewards_Championship_01.xml` also has `SpecificRouteID="10065"` and 30 animated
models. If you ever run a championship final on a new world, give it the same treatment. Any other cinematic with a
`SpecificRouteID` other than 10000 or empty will hang the same way.

This can also affect standalone campaign-type races: `post_race_flow.start_flow_offline`
checks `career.is_championship_complete` against the save's current championship, not
the custom event's `CampaignId`. A completed current championship can select the
championship ending even for Power Lap. Both route-specific rewards variants are
therefore generated and allowed by the loader. The championship variant removes its
30 animated models and 60 model tracks but keeps its own UI, bookmarks and loops.
Changing the event type to force the normal ending is deliberately outside this fix.
The optional player probe records the runtime event type, native progress/required
comparison and actual completion decision without modifying them.

### The code fallback we didn't need

If a data fix isn't possible (say, for every route at once), the wait's per-frame check is slot 0x70 of
`WaitForCutsceneCinematicReady`'s vtable. Hooking that pointer, calling the original, and firing the transition
yourself after a couple of seconds on your world only would also get past it **(guess: untested)**. The animated
models then just don't appear, as their update copes with a missing model. A stateflow edit isn't worth it: it would
change every race.

---

## 7. After the race: free roam on a custom world

`quit_race` reloads free roam through `global.load_correct_offline_freeroam_entity_group`, which asks
`switch_on_active_track` whether you're on the mainland or the island and loads that world's free-roam entity file.
On a custom world it answers "mainland", so the mainland's `entities_route_offline_freeroam.xml` is loaded on your
world, and anything your world's own free-roam group did (a way back, its own prompts, its own save point) is gone
until the next visit.

We fixed it by swapping that one file name for our world's own free-roam file in the entity file loader, on our world
only. After that the race was complete: sign-up, race, rewards, free roam on the track, and travel back.

One more trap in the same place: we answer "island" from `switch_on_active_track` for the map screen so our world gets
the island-style map. Answering that during the race flows too made the race pick up the island's race type, and it
showed as an orange "Scramble". Keep any such answer to the map screen only.

---

## 8. Things that don't matter (missing files you'll see in a file log)

- `gameplay_triggers_route_<id>.xml`: not needed.
- `tz_track_limits\tz_tl_base.tz` and `tz_tl_route<id>.tz`: track-limit zones (respawn planes, warning zones). Storm
  Island ships only an empty stub; the race runs without them.
- `SplitPoints` / `TurnSections` rows: no stock open-world route has any.
- `AITimes.xml` entries: no Storm Island route has one.

---

## 9. Checklist for a new circuit race

1. Database rows (section 1), with free ids, `RaceModeId 0`, `CustomWeather 0` and `TimeOfDayStart -1` if the player's
   weather and hour should stay.
2. A copy of the Test03 (or anthem) `triggers.tz` with your zone added twice, more than 200 m from any spawn.
3. A visibility answer so the race only shows on your world.
4. `Route<route>.nt` with grid, waypoints, gated checkpoints, `finish_line` and `end_position_`s, loaded by the route
   preload (hooked if your world id isn't 542 or 549).
5. `Route<route>.owt` if there are Drivatars.
6. `Cinematics\Global\RouteSpecific\<route>\PostRace_Rewards_Complete_01.xml` without the zone and the animated models.
7. Optional: `START_LINE_<route>` in `GameObjs.xml`.
8. On a custom world, the after-race free-roam group.

Back up the saves before testing: finishing the race writes a result into the career.

---

## Appendix: addresses (exe VAs, base 0x140000000)

| What | Address |
|---|---|
| Race activation files loader (`triggers.tz`, once per session) | 0x14050B180 (state at 0x1434BA4C8) |
| Activation creator (one per race row with a zone) | 0x140509860 |
| Zone name `race_trigger_zone_rt<route>` built | 0x140507020 |
| `GetEventVisibility` (career in rcx, race in edx) | 0x1403A9D80 |
| Route preload (LocatorsModule; world checks for 542 / 549) | 0x1405D8200 (the two calls we hooked: 0x1405D832A, 0x1405D833D) |
| Route list query for a world | 0x1405E77C0 |
| Race entity setup (gantry object names) | 0x14061DF90 |
| Point-to-point check (`RibbonConfiguration`) | 0x14098DC90 |
| Checkpoint tracking (reads `route_checkpoint_%03d`) | 0x14047A6F0 |
| `AITrackComponent` (loads the `.owt`) | 0x140720C70 |
| Stray distances query / track-limit zones | 0x1404C4640 / 0x1404BD3B0 |
| `WaitForCutsceneCinematicReady` vtable / per-frame check (slot 0x70, pointer at 0x142D34C90) | 0x142D34C20 / 0x140978D10 |
| Cutscene component "loaded and ready" | 0x1404DA3B0 |
| Cinematic ready (scene objects, then zone ids) | 0x1417468F0 |
| Zone id ready (missing id counts as not ready) | 0x141746810 |
| `SpecificRouteID` parsed into the wait list (skips 10000) | 0x141752ED0 |
| Zone request (unknown id: dropped) | 0x1417402A0 > 0x1413302C0 |
| "homespace" world flag set / zone streamer skip | 0x14133DECD / 0x141341AFB |
| Route-specific cinematic path, existence check, fallback to `Global\` | 0x1404D62A9, 0x1404D6324, 0x1404D6346 |
| Entity group file loader (after-race free roam) | 0x14050A2E0 |
| `SwitchOnActiveTrack`'s world compare (the full map's mainland or island choice) | 0x14093F191 |
