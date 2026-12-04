# How Forza Horizon 2's AI finds its way: race lines, roads and lanes

A write-up of what we have learnt about the data FH2's AI drivers (Drivatars) use, from taking the game's files and
code apart while porting circuits from Forza Motorsport 5. Everything here was worked out on the PC build
(`forza_durango_release_final.exe`, 24 Nov 2015), and most of it has been proven in game: a ported 13.6 km circuit
runs a full race with 7 Drivatars, and free-roam Drivatars cruise its lap.

Where something is a guess rather than proven, it says **(guess)**.

## The short answer

The AI works from three separate
layers of data, and a race uses a different one from free roam:

| Layer | File | Used by | Loaded |
|---|---|---|---|
| **The race line** | `Route<id>.owt` (FTWO) | Drivatars in a race, and the suggested driving line | When a race is activated |
| **The road graph** | `<track>_00.nav` (WVAN) | Car resets, routing, sat-nav, the map | At boot |
| **The AI lanes** | `<track>_00.oww` (FWWO) plus `LBWO` tiles inside the GeoChunks | Free-roam Drivatars and traffic | Tile list at boot, tiles streamed with the world |

So if you only want a race with AI on a new circuit, you need the `.owt` and the route `.nt` (plus database rows).
If you want cars driving around in free roam, you need the `.nav`, the `.oww` and the LBWO lane tiles.

---

## 1. The race line: `.owt` (FTWO v3)

### Where it lives and when it loads

`media\OpenWorld\<world>\AITracks\Route<id>.owt`, where `<world>` is the world's MediaName (`Anthem` for the
mainland, `Test03` for Storm Island) and `<id>` is the route id from the database.

It is **not** loaded at boot. When you accept a race:

1. the race activation loads the entity group `entities_route_race`;
2. that creates `route_race_fixed`, whose `AITrackComponent` gets `RouteName = "Route" + id`;
3. the component queues `game:\Media\OpenWorld\%s\AITracks\%s.owt` and fires `AITrackDataLoaded` when it arrives;
4. the race flow later waits on `wait_for_ai_training` before the countdown.

Stock files: 89 on the mainland (`anthem`), 27 on Storm Island (`test03`) and 30 in `test04`. All 146 parse exactly with the layout
below. The biggest, mainland `Route4999.owt`, is 1.25 MB with 26,056 points.

### What is in it

A **centre line with a lateral frame and a racing line**. That's all: no speeds, no braking points, no walls.

The shared container (used by `.owt`, `.oww` and LBWO alike):

```
16 B header   magic (4 chars), u32 version, u32 hash, u32 payload size (multiple of 16)
payload       padded to 16 bytes
16 B trailer  identical to the header
```

Arrays inside a payload are `count x record size`, each padded to 16 bytes. On disk, links are i64 indices (-1 =
none); the game fixes them up to pointers after reading.

FTWO payload, magic `FTWO`, version 3 (the hash is not checked for `.owt`; any value loads):

| Part | Size | Fields |
|---|---|---|
| Root | 32 B | u64 0, u64 0, u32 segment count, u32 point count, i32 -1, u32 0 |
| Segment | 48 B each | i64 first point, i64 next[3] (-1 = none), u32 point count, u32 next count, u32 flags, 4 B pad |
| Point | 48 B each | f32 pos x, y, z, 0; f32 side x, y, z, 0; i16 chi[8] |

- **Points** are **2 m apart** (stock 1.92-2.33 m).
- **side** is perpendicular to travel, pointing left (side = travel x up), and its **length is the half-width of the
  road in metres** (stock 2-7 m). So a point plus `side x chi` is a point across the road: chi -1 is the right edge,
  +1 the left edge.
- **chi** values are stored as i16 / 32767. Only the first three are read:
  - `chi[2]` is the **racing line** (smooth, roughly -0.9..+0.9 on stock routes);
  - `chi[0]` / `chi[1]` are a left/right pair, about -0.5 / +0.5 on stock routes (guess: lane centres);
  - `chi[3..7]` are always `0, 0, 0, +1, -1` and are never read.
- **Segments**: 111 of the 146 stock files are a single segment. Circuits link the last segment back to segment 0
  (`next = [0]`); point-to-point routes have no next. Flags: 1 = main path; 2 and 4 = short alternative branches that
  split off and rejoin within 9-20 m (guess: either side of a traffic island).
- **Point 0 doesn't have to be the start line.** The grid and finish come from the route's `.nt` (below).

### How the game uses it

- The race AI turns the points into a sliding window of "TrackMatrix" waypoints (pos, side and chi; the game's own
  wall and kerb chi slots default to ±1).
- **Speeds and braking are computed by the game** from the geometry when the race loads ("AI training", tunables in
  `EntityModel\AI\RacingAI.xml`: curb and wall margins, braking and lateral tables). Every byte of a point is
  accounted for, so there is no room for a speed profile in the file.
- The **suggested driving line** draws the same data: `pos + side x chi[line]`, coloured by the car's speed.
- **Walls never reach the race AI as data.** Its limits are the side vector's ends (chi ±1) minus RacingAI.xml's
  margins. Make side the real half-width to the kerbs and the AI stays on the tarmac.

### The route `.nt` that goes with it

`media\tracks\<world>\trackroutes\Route<id>.nt` is plain XML: a `<TrackLocators>` list of named locators, each with
a 4x4 `SceneTransform` (rows: right, up, forward, position). The names the race reads:

| Locator | What it is |
|---|---|
| `start_location_NNN` | The grid slots (forward pointing up the track) |
| `route_waypoint_NNN` | Progress points along the route |
| `route_checkpoint_NNN` (+ `_left` / `_right`) | Checkpoint gates, usually wider than the road |
| `finish_line` | The start/finish line |
| `end_position_NNN` | Where cars park after the finish (stock: 21-31 m past the line, facing back) |

On a stock circuit (Storm Island route 641) the finish line is also waypoint 0.

### What else a race needs (database and flow)

- Rows in `Tracks` (route id, `MediaTrack` = the world, `UseCrossCountryAI = 0` for a circuit), `AnthemEvents` and
  `AnthemEventRaces` (`NumberOfAIDrivers`, laps, race mode: 0 = LapsRace; Storm Island's 32 is the off-road scramble).
- A race trigger zone `race_trigger_zone_rt<route>` in the world's `triggers.tz` so an activation is created.
- A `START_LINE_<route>` game object if you want the stock finish gantry in the cutscene.
- `AITimes.xml` entries are optional; no Storm Island route has one.

---

## 2. The road graph: `.nav` (WVAN v0x100)

`media\tracks\<T>\Ribbon_00\<T>_00.nav`, loaded at boot. This is the open world's **road network**: nodes and
polylines with tags. It isn't what race Drivatars drive on, but everything about roads in free roam reads it: car
resets, routing, the map and the sat-nav line.

Container as above (magic `WVAN`, version 0x100). The payload is a 0x70-byte root (pointer slots, then nine i32
counts at +0x48) followed by nine tables, each padded to 16 bytes with `?`:

| Table | Record | Fields |
|---|---|---|
| nodes | 40 B | i64 first node_roads index, i64 first prop (-1 = none), u32 key (unique, ascending), f32 x, y, z, u32 road count, u32 prop count |
| roads | 24 B | i64 first road_nodes index, i64 first prop, u32 node count, u32 prop count |
| road_nodes | 8 B | i64 node index: each road's polyline, in order |
| node_roads | 16 B | i64 road index, u32 the node's position in that road, 4 B pad |
| props | 16 B | i64 key index, i64 value index |
| keys, vals | 8 B | i64 byte offsets into the strings |
| key strings, value strings | | NUL-terminated, sorted, unique |

Tags (props) on roads and nodes include `road_type` (`none`, `a`, `b`, `dirt`, `freeway_large` and so on),
`traffic_density_name`, `ai_disabled`, `traffic_disabled` and `oneway_forward`.

Rules every stock file keeps: first-index fields are running sums of the counts; a node's node_roads entries are in
(road, position) order; **every node belongs to a road** (the free-roam spawner dereferences a null pointer if it
walks onto a node with no road).

> Credit: the table widths and footer were cross-checked against suderek22's `openworld_navigation.py` in the
> FH2_TopGearDLC project (MIT licence).

### Two traps with `.nav`

- **The hash is not just a checksum: it ties the file to your save.** Loading a `.nav` writes its build hash into
  the save's road-discovery record for that world slot. If you load a new road graph into an existing world's slot
  with a different hash, the player's road discovery for that world can be cleared. Reuse the slot's own hash.
- **`road_type` other than `none` makes a road discoverable**: driving it sets discovery bits, shows "road
  discovered", pays XP and changes the world's statistics. For a race circuit or a test track, keep `road_type=none`.

---

## 3. The AI lanes: `.oww` + LBWO tiles

This is what free-roam Drivatars and traffic actually drive on.

### The tile list: `.oww` (FWWO v0x102)

`media\tracks\<T>\Ribbon_00\<T>_00.oww`, loaded at boot. Payload: i32 tile count, f32 tile size (200.0), 8 bytes
pad, then i16 x, z per tile (tile (x, z) covers x*200 .. x*200+200, same for z). Stock lists hold only tiles that
have roads, in z, x order.

- **A count of 0 (or no file) means no AI world**, and the traffic/Drivatar spawner then skips all its work: no free-
  roam AI at all.
- A listed tile with no lane data is quietly empty: no failed load, no retry, no crash.
- The `.oww` hash matters: **every LBWO tile must carry the same hash as the `.oww`**, or it's rejected.

### The lane tiles: LBWO v0x102

LBWO blobs aren't loose files. They sit inside the track's GeoChunks under the key `0x03000000 | tile id`, where the
tile id is the tile's index in the `.oww` list. They are **pushed to the AI world by terrain streaming**: a tile
arrives when a GeoChunk cell that lists it (a record `{object id, 0x03000000 | id}` in the `.pvs` cells) loads. The AI
world never asks for a tile.

Each tile is a 0x70-byte root (eight array pointers, +0x40 u32 tile id, +0x44 i16 tile x, z, eight u32 counts,
+0x68 a "loaded" byte that must be 0) followed by eight linked arrays:

| Array | Record | Meaning |
|---|---|---|
| **A** | 32 B | One per lane **segment**: -> B, -> D, u32 segment id (unique across the world), **i16 node0, node1 = `.nav` node KEYS** (the lane runs node0 -> node1), u32 flags, u8 density at node0 and node1 (ids from `Densities.xml`), i16 junction node key on connectors (else -1) |
| **B** | 24 B | The segment's **lane polyline**: -> first C point, u32 point count (one per ~2 m), then fields that are 1, 0, 1 on normal road segments |
| **C** | 48 B | **Lane points, exactly the `.owt` point format**: pos, side (half-width), chi[8] |
| **D** | 64 B | Per segment: -> F at each end, -> four E, -> H; +0x38 four bytes = lanes forward at node0, node1, backward at node0, node1 (two-way road: 1,1,1,1; one-way two-lane: 2,2,0,0); +0x3C junction bits |
| **E** | 16 B | Lane sample points (xyz) at **40 % and 60 %** of the segment, forward pair then backward pair (-1 when a direction has no lanes) |
| **F** | 24 B | A **gate** at a node: -> two G, u16 number of segments meeting at that node world-wide, u16 2 |
| **G** | 16 B | Gate ends (node ± 0.5 x side) and the surface up vector at each |
| **H** | 8 B | Per lane: f32 **lane length in metres**, f32 **curvature radius in metres** (guess for the radius, from the numbers) |

A flags seen in stock data: 0x400 always; 0x001 traffic disabled; 0x002 one-way; 0x100 road type none; 0x200 AI
disabled; 0x008 probably shortcut.

Lane chi in C: `chi0` / `chi1` are the centres of the forward and backward lane groups (-0.5 / +0.5 on two-way
roads); a group of n lanes fills its half, lane k at `chi_dir - 1 + (2k+1)/n`. `chi2` is about 0 on two-way roads
(guess: a preferred line).

**H holds no speed.** Earlier notes (ours included) read H as speeds; it is lane length and a radius. Free-roam
speeds come from the AI's own curvature handling and difficulty.

### How a free-roam Drivatar picks a lane

The spawner walks the **`.nav` road graph** from the player's node (up to 100 steps), and for an edge between two
nodes it looks up the lane whose A record has exactly those two node keys, in the tiles within ±1 of node0 (either
order). So the `.nav` and the LBWO lanes have to agree: **every `.nav` edge you want cars on needs an A record with
its two node keys**. Free-roam festival Drivatars also need the world's entity group to include the spawner
(`FreeroamDrivatarComponent`, as Storm Island's `driving_to_event_sign_up` entity does) and a spawn mode that allows
festival cars.

Density bytes decide what spawns there: in our test one density id was set to a festival-only entry (Drivatars, no
traffic).

---

## 4. Building it for a new circuit (what worked for us)

Forza Motorsport 5's tracks ship an `AI.zip` per layout whose `Track.geo` maps almost 1:1:

| FM5 Track.geo | FH2 point |
|---|---|
| fWaypointX, fWaypointZ, fWaypointY | pos x, y, z (FM5 is z-up in that file) |
| fNormalX, fNormalZ, fNormalY | side (same convention; its length is the half-width to the kerbs) |
| fChiOptimal | chi[2], clamped to ±1 |
| (none) | chi[0] / chi[1] / chi[3..7]: copy the stock constants |

Same 2 m spacing, same sign conventions; every FM5 layout we checked is a closed loop. For a circuit:

1. **Race:** one `.owt` with a single looping segment (flags 1, `next = [0]`), a route `.nt` with the grid,
   checkpoints and finish line, the database rows and the trigger zone. This alone gives a full race with Drivatars
   and the suggested line. No `.oww` or lanes needed.
2. **Free roam:** a `.nav` with the lap as roads (`road_type=none`), then lanes: one LBWO A record per `.nav` edge,
   the `.owt` points as C, one-way two-lane shape (A flags 0x503, D lanes 2,2,0,0), tiles cut at 200 m borders, an
   `.oww` listing them, and every tile written into the GeoChunks under key type 3 and listed in the `.pvs` cells.
   A one-way layout matters: a two-way lap puts half the cars driving against the race direction.

Things to check offline before going in game: points 2 m apart, the loop closes within 2 m, side perpendicular to
travel, points sitting on the collision surface (within a few cm), every LBWO hash equal to the `.oww` hash, every
`.nav` edge found by the A-record lookup.

---

## 5. Open questions

- What reads E, G, H and F's counts at run time, and how strictly the AI uses H's radius.
- Which TrackMatrix chi slots are lanes, kerbs and walls exactly (0/1 and 4..7).
- Whether a race can run solo with only the `.nt` and no `.owt`. Stock data has one natural test: Storm Island route
  2646 has a trigger zone and AI but no `.owt`.
- What `UseCrossCountryAI = 1` (every Storm Island route) makes the race AI read beyond the `.owt` (guess: the `.nav`
  and lanes, for off-route recovery).

## Appendix: addresses (exe VAs, base 0x140000000)

| What | Address |
|---|---|
| Container header read | 0x1418E3410 |
| FTWO reader / payload parse | 0x1418E0480 / 0x1418E0300 |
| `.owt` point -> TrackMatrix waypoint | 0x1418D0D30 |
| AITrackComponent load (builds the `.owt` path) | 0x140720C70 |
| FWWO (`.oww`) reader | 0x1418E0620 |
| LBWO reader / payload parse / insert | 0x1418DFDF0 / 0x1418DFF60 / 0x1418CD920 |
| Nearest lane between two nodes | 0x1418D8660 |
| Spawner update (skips without an AI world) | 0x140729A70 (gate at 0x140729AB5) |
| Suggested line update | 0x140FB28C0 |
