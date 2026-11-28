# Upstream plan: native custom browser pages

Target: [Trinculo54/fh2-mod-platform](https://github.com/Trinculo54/fh2-mod-platform), based on 2.9.0 / API 10. The TrackLoader development port lives in `../FH2-Mod-Platform-TrackLoader-2.9.0`; the older 2.8.0 experiment and its investigation notes remain in `../FH2-Mod-Platform/docs/island-featured-tile-notes.md`.

## Proposed PR scope

1. Add an optional `IslandFeatured` tile owner to `FH2Page`, with size-checked trailing fields (`tab_title`, `tile_title`, `on_tile`). Keep existing `FH2Page` layouts valid. Decide with the maintainer whether this should be a general tile registration API before assigning the next public API version.
2. Add a platform-owned ordinary button at the Storm Island featured tile's navigation cell, while keeping the original live tile and its stock handlers intact. Show the custom button only while an owner is registered. Use named native text controls and explicit empty-then-value text refresh on pause reuse; the old bound caption could have the right stored value and still render blank.
3. Route `on_tile` and page `on_button` results through native Back. Add explicit results for resume, native Island entry, and native mainland return. Preserve the stock entitlement/install checks and original Expansion Packs event route. Reject actions when the current map is not eligible or free roam has not settled.
4. Keep the page's XAML, selection slots, artwork, metadata, and travel decisions in TrackLoader. The platform supplies a stable page host, controller focus, help bar, tile ownership, and safe close/transition actions. Document the callback contract, ownership, version checks, and thread rules in `include/fh2mod.h` and `docs/api.md`.
5. Split the contribution into reviewable commits: API and docs; tile/XAML and caption lifetime; transition results; fixture and live regression evidence. Remove TrackLoader-specific names from the public implementation and avoid changing unrelated 2.9.0 features.

## Acceptance evidence for the PR

- A mod using the previous API still loads and its existing page/tile behavior is unchanged.
- Platform tests cover registration, duplicate tile ownership, size-checked old page descriptors, generated XAML, button binding, and all result codes.
- TrackLoader opens Tracks without Storm Island installed; the gallery retains focus and visible tile captions after repeated Back, tab changes, and pause reopenings.
- Native Storm Island travel still uses the game's checks. Custom travel closes the page and pause menu once, enters the requested map, and guarded mainland return works twice in one session.
- MODS, YOUR MODS, Exit Game, pop-ups, car packs, translations, and ordinary featured tiles still work on 2.9.0. Validate on the exact supported game build and log the running platform version.

The PR should include source and test fixtures, not the built `DWrite.dll` or game assets. The native browser UI is a page API extension; it does not embed an external web browser engine.
