# Top Gear Studio homespace for FH2

## Scope and source

Port the FM4 Top Gear Studio environment into a separate FH2 homespace. The eventual player flow starts at a garage entrance on the custom Top Gear map, opens the studio with the current car, and returns the player to the entrance on exit. The initial milestone is a standalone scene load with correct textures, lighting, and car placement. Garage services are a separate integration milestone.

`source/HomeSpace04` contains the loose FM4 files and all 46 decoded `bin.zip` entries under `bin/`. The loose files include the XPR2 car cubemap, settings, and Ribbon 00 collision, visibility, and crowd data. `source/reference` contains the FM4 database and decoded EN and DEV track string tables. FM4 track 310 and environment 39 identify the donor. Keep source files read-only during conversion and put generated artifacts under a separate build directory.

## 1. Establish an FH2 donor baseline

- Use `Anthem_1.0.0.64_x64__8wekyb3d8bbwe/Mount/media/tracks/homespace02` as the native layout reference. Baseline-load it with the current Top Gear build using the existing pause Autoshow flow. Capture the load and return sequence, camera and locator selection, and the archive and resource paths that resolve.
- Reuse FH2 track ID `310`, environment ID `39`, and media name `HomeSpace04` for the studio. Both mounted database copies (base and media override) contain the inherited row with `RibbonIndex=0`, `IsHomespace=0`, `Active=0`, `ContentId=99`, and `MediaTrack=542`. The mounted track directory supplies `homespace02` as its only homespace.
- The decoded retail and debug stateflow archives contain no reference to track 310 or HomeSpace04. Retail `global.xml` explicitly calls `LoadHomespace` with track 308. The Top Gear loader also uses 308 for the native Autoshow transition. The inherited database references found for the studio are a split point at 0.5 and four environment loading-image rows. Neither is an entry flow.
- Apply a session-scoped update to the existing rows and mount the converted assets under `homespace04`. Set `IsHomespace=1` and use native row 308 as the reference for access flags, including `ContentId=0` for the base homespace. Both rows already use `MediaTrack=542`. Review the inherited split point and loading-image rows against the studio's needs. Supply FH2 display strings and hide the studio from race lists and map selection until its entrance exists.
- The audit is static. Before enabling the new garage entrance, trace the stock garage and Autoshow transitions in an unmodified FH2 session, then run the equivalent smoke test after registering 310. Verify stock flow still loads 308 and the studio transition explicitly selects 310.

## 2. Rebuild geometry and ribbon data

- Inspect the 15 FM4 `HomeSpace04out.*.rmb.bin` files and `HomeSpace04.stx.bin` together with the CAFF resources. Export mesh positions, indices, UV sets, normals, vertex colors, material assignments, and transforms. Check their bounds and draw the surfaces before assuming which mesh carries the wrapped studio photo. Keep the photo mesh, floor, and any foreground pieces that affect framing, occlusion, or car placement.
- Convert axes, winding, units, and normals once and validate the result against the showroom car position. Preserve the photo UVs and material splits. For the first load, use a small FH2-native scene with a minimal zone layout and one ribbon. Build a floor collider and any necessary bounds, generate matching collision bindings and visibility, and add the car pose, entry/exit reference, and camera locators using the donor schemas.
- Use the native donor to determine which optional resources need valid empty files or inherited references. Inspect TrackSettings, ribbon locator/camera and trigger XMLs, lighting and time-of-day bindings, and collision and visibility data. The FM4 ribbon folder lacks a loose locator or camera set, so author and validate these against the converted scene.
- Reuse the existing FH2 serializers and packaging pipeline where the input contract fits. Start with `PORT_GRAPH.md` and `TECHNICAL_INFO.MD` in the parent project. The FM4 files are inputs to an importer. Emit FH2 resource descriptors, matching chunk maps and geometry archives, and an FH2-compatible `bin.zip` using the donor as the shape reference.

## 3. Make every material reference resolve

- Build a resource manifest from the studio mesh materials and STX references. The source includes nine BIX1 files with matching `_B.bix` payloads, three additional CAFF `_0x*.bin` files, six effect objects, and the loose XPR2 cubemap. Inspect all of these for texture or material dependencies. Track each source ID, file, format, dimensions, mip or face count, color space, target path and ID, and every material slot that uses it. Check for external/shared resources and record any dependency absent from the supplied dump.
- Decode Xbox 360 texture layout using the descriptor for each resource. Validate endian handling, tiling, mip offsets, alpha, and cubemap face order before encoding. Export previews to catch shifted blocks or wrong orientation. Keep photo/diffuse color in sRGB where appropriate and normal, mask, and lighting data in the format and color space expected by the selected FH2 materials. Preserve or regenerate full mip chains, checking photo seams and edge samples at distance.
- Bind the wrapped photo to an FH2 material that reproduces its baked appearance. Start with a native unlit/emissive or low-lighting donor material whose slots and render state are known. Test the photo mesh alone, including camera-side culling, UV orientation, wrap/clamp behavior, and exposure. Add the floor and foreground materials separately. Map the FM4 shader roles to FH2 shaders and constants rather than carrying Xbox 360 effect objects into the runtime package.
- Treat `staticcarcubemap.xpr` as a separate car-reflection input. Use a known FH2 showroom probe for the first test, then decode and validate the FM4 cube and convert it to the native probe layout if it improves the match. Check face orientation and exposure on a reflective car and compare both probes under the same camera and lighting.
- Encode textures using the matching FH2 donor layouts and build resident/streamed registrations together with material bindings. `repack_media.py` provides examples for native probe diffuse layout and material texture binding. Run an offline closure check that resolves every material slot and cubemap to a packaged or explicitly shared resource, then inspect the result in FH2 through a cold load and repeated visits.

## 4. Add the Top Gear garage entrance

- Start with a separate studio visit entry to isolate asset, registration, and camera failures from outpost interaction. Use `build_dlc.py`, `build_session.py`, and `build_visit.py` as references for the current session registration and visit flow. Confirm whether the existing entry path can load a homespace lifecycle directly or whether the native showroom transition needs its own entry path.
- Inspect a working stock outpost interaction before wiring the Top Gear entrance. Trace its functional-location entity, prompt and confirmation, eligibility checks, camera target, destination selection, and close/return flow. The current Top Gear `add_autoshow_reference()` in `build_visit.py` already supplies an `in_game_functional_location` with `Autoshow\autoshow_cameras_01.xml`. Treat that as a camera lookup reference. Inspect `RoadTripLocations` and `DestinationHubs` only if the traced outpost flow uses them.
- Add a Top Gear entrance location linked to the studio. Save the originating track, visit context, and a clear return locator before the swap. Debounce input while loading. Return to the Top Gear locator and restore the current car, camera/input ownership, and free-roam state on close. Handle cancelled and failed transitions without stranding the player. Restore the correct exterior even when Top Gear itself is an active custom visit.
- Extend the session state handling deliberately. `track_session.h` currently recognizes native Autoshow track 308 as a temporary child of a custom visit. Give the studio equivalent lifecycle handling for its own registered ID. Add native garage services only after the studio round trip works and the stock service prerequisites are understood.

## Acceptance checks

1. An isolated FH2 session resolves track 310, environment 39, Ribbon 00, and the HomeSpace04 media path. Native HomeSpace02 and the Top Gear map still load through their existing routes.
2. The packaged texture manifest has zero unresolved references. In game, the wrapped photo remains correctly oriented and continuous at seams and across mip changes. The floor, foreground geometry, car reflections, exposure, and camera framing look correct with dark and reflective cars.
3. The current car sits on the floor without clipping or falling. The configured camera views load and the scene stays stable on a second visit.
4. Enter and exit from Top Gear twice in one session. Verify same-car return at the intended locator, restored input, usable free roam, and normal pause Autoshow behavior. Exercise cancellation and a failed studio load before enabling garage services.

The first conversion pass exports the 15 RMB chunks into 18 OBJ primitives with 2,882 triangles under `build/studio-meshes`. Chunk 00008 contains the floor and outer ring, and 00009 contains the panorama dome. Some prop sections appear in two chunks with alternate material names. Resolve those variants through the STX and RMB material data before selecting the runtime draw set.

The nine BIX top mips are in `build/studio-initial`. The three standalone CAFF textures are in `build/studio-caff-decoded`. CAFF resource 0x0D is the 4096 × 2048 studio panorama, with a linear HDR export, a display preview, and the packed source channels. Resource 0x0B is a six-face BC1 cube with source face order preserved. CAFF resource 0x0E is a 256 × 256 packed HDR texture. Its material role and the separate loose XPR2 cubemap still need verification.

The FH2 room component is staged in `build/native-room`. It contains three native model bundles for the skydome, floor, and ring, the donor emissive material, two BC7 texture bundles, and a verified GeoChunk0 and ChunkMap0 pair. Build it with `build_native_room.py` using the native FH2 HomeSpace02 track directory, the OBJ exports, and the encoded swatches.

The first-pass texture bundles are 1024 ? 1024, single-mip BC7. The panorama uses the display-referred HDR preview, resampled to the square test template while retaining normalized UVs. Both floor surfaces share the color floor texture for this pass. The original HDR panorama and higher-resolution floor data remain available for the production material pass. The BC7 converter supports explicit tile mode 14 for the native map texture templates.

The scene is assembled under `build/studio-scene/HomeSpace04`. It has one visibility zone, three draws, four texture requests, and one streamed physics template converted from the original 40 FM4 collision triangles. The default FH2 specular and diffuse probes and showroom cameras come from HomeSpace02. The car origin resolves to zone 0 and has an original collision hit at Y = 0.0001994. The track tree passed the existing FH2 media validator before the native-layout support ZIP was assembled and checked.

The isolated load test is staged under `build/studio-smoke`. It contains the scene, copies of both registration databases, and a rebuilt native stateflow archive that selects track 310 through the original LoadHomespace behavior. Only global.xml changes inside this diagnostic archive, where the homespace destination is changed from 308 to 310. Use this diagnostic in a disposable FH2 mount to test the existing Autoshow path, then inspect camera framing, car grounding, panorama orientation, and material resolution. Keep stock stateflow for the production garage integration.

The build uses a single-mip BC7 descriptor and a resident fallback for the room textures. Runtime behavior for these descriptors, the donor probes and cameras, and the support assets requires a live FH2 load. A separate Top Gear garage entrance and return lifecycle remain to be built after that test.


## Top Gear Autoshow test

`build/topgear-autoshow-test` combines the Dunsfold RC9 helipad concrete-donor pack with the studio scene and a fresh standalone TrackLoader build. The Dunsfold manifest is the only browser entry. Its hashed SQL registers Dunsfold and activates HomeSpace04 as homespace track 310 with `Active=0`. Career saving is gated during the visit.

The override changes the native Autoshow pause setup to call `LoadHomespace` with 310. The shared global and garage stateflows still use 308. The Autoshow override applies to the test runtime's pause Autoshow, including when called from Dunsfold. TrackLoader temporarily suspends Dunsfold's visit while the native swap goes to 310 and resumes its visit after the return to 10000.

The test files were installed additively in `F:/fh2port-azimuth1.0`. See `build/topgear-autoshow-test/installed-paths.json` for the four added paths. In the first live session, the TrackLoader catalog listed only track 10000 and Dunsfold reached gameplay-ready state. The log reported several Dunsfold FileChunk read failures during entry. Studio rendering and the round trip through Autoshow are pending.

The first live attempt reached Dunsfold and the browser catalog contained only Dunsfold. Opening Autoshow loaded HomeSpace02, showing that the loose Autoshow XML was insufficient. The retry is in `build/topgear-autoshow-test-packed`. Its native stateflow ZIP differs from stock only in autoshow.xml, and its TrackLoader mounts the four studio archives explicitly when StudioAutoshow is enabled.

The packed retry was installed and its stock archive, DLL, and manifest were backed up under `build/topgear-autoshow-test-packed/runtime-backup`. FH2 mounted all four studio archives and its live database contained rows 308, 310, and 10000 with the expected homespace flags. On the first packed retry, FH2 threw an unhandled C++ exception during the Dunsfold swap after requesting paths built from an invalid track descriptor. Autoshow had not run in that session.

Further live tests use the Azimuth runtime at `F:/fh2azitest`. This launcher uses the shared FH2 game mount under `F:/fh2port-azimuth1.0`. The test runtime's previous Top Gear manifest, registration SQL, and TrackLoader DLL are backed up in `F:/fh2azitest/test-backups/studio-autoshow-packed`. The installed Dunsfold media and visit catalogs matched the concrete-donor test package before the update.

The test runtime also has Eboladrome installed. Startup now detects the studio option on the enabled Dunsfold manifest even when Eboladrome is the first enumerated pack. A live catalog query on the test runtime listed Eboladrome and Dunsfold and no Studio entry.

The shared-state XML retry still loaded HomeSpace02 from Dunsfold. The game binary has a second direct caller of the native homespace loader, which passes 308 without constructing the XML LoadHomespace behavior. Stock stateflow was restored. The opt-in StudioAutoshow loader diagnostic now matches the direct caller's return address, requires Dunsfold to be current, and changes only its 308 request to 310. It logs the redirect independently of the asset request.

## Dunsfold studio outpost

The Autoshow diagnostic is retired. Stock stateflow is restored and the current TrackLoader build contains no native Autoshow redirect. Track 310 stays registered as a hidden homespace.

The test pack at `build/studio-outpost-test` adds an activation location and Workshop icon to the Dunsfold route group at X 357, Y -0.297269, Z 233. The height was measured against the installed Dunsfold physics archive. The 12 m prompt uses the native festival activation template and requests track 310 through a track-local flow. The flow uses the current car and follows the native showroom cleanup order to resume the original drive. Fast travel is disabled for this test.

The pack is installed in `F:/fh2azitest`. Backups are in `F:/fh2azitest/test-backups/studio-outpost`. The prompt, icon, first studio render, and return require in-game confirmation.

The live outpost check found neither the prompt nor the icon. Dunsfold's entry flow replaces the first track_route entity group with entities_trackloadercps_native_race after starting free roam. The first test placed the outpost in the group that was replaced. The revised build at `build/studio-outpost-active-route` places it in the final group, loads an explicit spherical trigger before creating the route entities, and supplies separate world-map and minimap providers. It uses the stock activation components without the mainland Garage feature gate.
