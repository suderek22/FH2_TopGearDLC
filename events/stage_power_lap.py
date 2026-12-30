"""Stage the solo race assets in a copy of a supplied Top Gear package."""
import argparse
from pathlib import Path
import json
import re
import shutil
import sqlite3
import sys
import xml.etree.ElementTree as ET

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent
for search_path in (PROJECT, HERE):
    if str(search_path) not in sys.path:
        sys.path.insert(0, str(search_path))

from build_media import media_catalog
from build_prop_test import atomic_write, digest

FILES = HERE / "power-lap"
SOLO_SQL = HERE / "solo_power_lap.sql"
SOURCE = PROJECT / "test-0.7.5-rc1-runway-paint/fh2-mods/CustomTracks/TopGear"
TARGET = FILES / "staged-0.7.5/TopGear"
GLOBAL_MEDIA_OVERRIDES = (
    ("Cinematics\\Global\\RouteSpecific\\5075\\PostRace_Rewards_Championship_01.xml",
     FILES / "staged-rc5/mediaoverride/Cinematics/Global/RouteSpecific/5075/PostRace_Rewards_Championship_01.xml"),
    ("Cinematics\\Global\\RouteSpecific\\5075\\PostRace_Rewards_Complete_01.xml",
     FILES / "staged-rc5/mediaoverride/Cinematics/Global/RouteSpecific/5075/PostRace_Rewards_Complete_01.xml"),
    ("Cinematics\\Global\\RouteSpecific\\5075\\PreRace_Intro_Complete.xml",
     FILES / "staged-rc5/mediaoverride/Cinematics/Global/RouteSpecific/5075/PreRace_Intro_Complete.xml"),
    ("Cinematics\\Global\\RouteSpecific\\5076\\PostRace_Rewards_Championship_01.xml",
     FILES / "staged-rc5/mediaoverride/Cinematics/Global/RouteSpecific/5075/PostRace_Rewards_Championship_01.xml"),
    ("Cinematics\\Global\\RouteSpecific\\5076\\PostRace_Rewards_Complete_01.xml",
     FILES / "staged-rc5/mediaoverride/Cinematics/Global/RouteSpecific/5075/PostRace_Rewards_Complete_01.xml"),
    ("Cinematics\\Global\\RouteSpecific\\5076\\PreRace_Intro_Complete.xml",
     FILES / "staged-rc5/mediaoverride/Cinematics/Global/RouteSpecific/5075/PreRace_Intro_Complete.xml"),
    ("EntityModel\\entities_trackloadercps_postrace.xml",
     FILES / "runtime-test/mediaoverride/EntityModel/entities_trackloadercps_postrace.xml"),
    ("OpenWorld\\TopGearCPS\\AITracks\\Route5075.owt",
     FILES / "staged-rc5/mediaoverride/OpenWorld/TopGearCPS/AITracks/Route5075.owt"),
    ("OpenWorld\\TopGearCPS\\AITracks\\Route5076.owt",
     FILES / "staged-rc5/mediaoverride/OpenWorld/TopGearCPS/AITracks/Route5075.owt"),
)


def add_solo_race_flow(flow, race_group):
    root = ET.SubElement(flow, "state", id="solo_power_lap_root")
    control = ET.SubElement(root, "behavior", id="GameControlWrapper",
                            force_take_control="false", allow_failure="true")
    ET.SubElement(control, "transition", id="onFailedToTakeControl")
    ET.SubElement(root, "node", state="solo_power_lap_activation")
    activation = ET.SubElement(flow, "state", id="solo_power_lap_activation")
    ET.SubElement(activation, "behavior", id="GameControlWrapper")
    ET.SubElement(activation, "behavior", id="SystemSpeechEventWrapper", context="GenericUIMenu")
    ET.SubElement(activation, "node", state="race_trigger_activation.load_cutscenes")
    ET.SubElement(activation, "node", state="global.stop_car_gradual")
    ET.SubElement(activation, "node", state="in_game_ui.enter_keep_ai", stop_car="true")
    ET.SubElement(activation, "node", state="race_trigger_activation.set_radio_mode_race_activation")
    entry = ET.SubElement(activation, "node", id="race_entry",
                          state="race_trigger_activation.offline_race_entry_flow")
    ET.SubElement(entry, "exit", id="enter_race", target="solo_power_lap_prepare")
    ET.SubElement(entry, "exit", id="exit_flow", target="solo_power_lap_freeroam")
    ET.SubElement(entry, "exit", id="enter_road_trip", target="solo_power_lap_freeroam")
    ET.SubElement(entry, "exit", id="enter_showcase", target="solo_power_lap_freeroam")
    prepare = ET.SubElement(flow, "state", id="solo_power_lap_prepare")
    ET.SubElement(prepare, "node", state="race_trigger_activation.prepare_offline_race_activation")
    ET.SubElement(prepare, "node", state="global.unload_player_car")
    ET.SubElement(prepare, "node", state="global.load_player_car", set_focus_car="true")
    ET.SubElement(prepare, "node", state="global.restore_car_position")
    ET.SubElement(prepare, "node", state="global.wait_for_loading_complete")
    ET.SubElement(prepare, "node", state="global.load_entity_group",
                  entity_group_file="entities_route_race", allow_replace_if_group_exists="true")
    ready = ET.SubElement(prepare, "node", id="set_ready_flag", state="global.set_ready")
    ET.SubElement(ready, "exit", target="solo_power_lap_enter_race")
    enter_race = ET.SubElement(flow, "state", id="solo_power_lap_enter_race")
    ET.SubElement(enter_race, "node", state="global.enable_mixer_snapshot", snapshot="BASE_Loading")
    switch_render = ET.SubElement(enter_race, "node", id="switch_render_mode_race",
                                  state="global.switch_render_mode_race")
    ET.SubElement(switch_render, "exit", target="solo_power_lap_announce_ready")
    announce_ready = ET.SubElement(flow, "state", id="solo_power_lap_announce_ready")
    ET.SubElement(announce_ready, "node", state="global.broadcast_event",
                  event="TrackLoaderCpsSoloPowerLapRaceReady")
    freeroam = ET.SubElement(flow, "state", id="solo_power_lap_freeroam")
    ET.SubElement(freeroam, "node", state="race_trigger_activation.prepare_for_free_roam")
    radio = ET.SubElement(freeroam, "node", state="global.set_radio_mode_free_roam")
    ET.SubElement(radio, "exit", target="solo_power_lap_freeroam_render_mode")
    freeroam_render = ET.SubElement(flow, "state", id="solo_power_lap_freeroam_render_mode")
    freeroam_switch = ET.SubElement(freeroam_render, "node", state="global.switch_render_mode_race")
    ET.SubElement(freeroam_switch, "exit", target=".exit")
    restore = ET.SubElement(flow, "state", id="solo_power_lap_restore_car")
    ET.SubElement(restore, "node", state="global.wait_for_event",
                  event="TrackLoaderCpsSoloPowerLapRaceReady")
    ET.SubElement(restore, "node", state="global.wait_for_event", event="RaceQuit")
    ET.SubElement(restore, "node", state="global.wait_for_event", event="StartDriving")
    ET.SubElement(restore, "node", state="global.unload_player_car")
    ET.SubElement(restore, "node", state="global.select_in_current_garage_car", clear_forced_pi="true")
    ET.SubElement(restore, "node", state="global.load_player_car", set_focus_car="true")
    ET.SubElement(restore, "node", state="global.restore_car_position")
    ET.SubElement(restore, "node", state="global.wait_for_loading_complete")

    solo_race_group = ET.fromstring(ET.tostring(race_group))
    solo_race_group.set("id", "trackloadercps_solo_power_lap")
    solo_racer = solo_race_group.find("entity[@id='power_lap_race']")
    solo_racer.set("id", "solo_power_lap_race")
    target_flow = solo_racer.find("component[@id='race_activation_flow']/property[@id='TargetFlow']")
    target_flow.set("value", "trackloadercps.solo_power_lap_root")
    event_id = solo_racer.find("component[@id='career_race_options']/property[@id='EventRaceId']")
    event_id.set("value", "90751")
    watcher = ET.SubElement(solo_racer, "component", type="GameStateMachineComponent", id="restore_forced_car")
    ET.SubElement(watcher, "property", id="TargetFlow", value="trackloadercps.solo_power_lap_restore_car")
    ET.SubElement(watcher, "property", id="Autostart", value="true")
    return solo_race_group


def record_media_file(report, relative, destination, logical):
    row = next((row for row in report["files"]
                if row["media_path"].casefold() == logical.casefold()), None)
    if row is None:
        row = {}
        report["files"].append(row)
    row.update(
        path=str(relative),
        sha256=digest(destination),
        bytes=destination.stat().st_size,
        media_path=logical,
        game_media_path="game:\\media\\" + logical,
        override_relative_path=str(relative),
    )


def render_visit_catalog(visit_report):
    records = []
    for row in visit_report["files"]:
        media_path = row["media_path"].replace("/", "\\")
        records.append(f'{row["sha256"]}\t{row["bytes"]}\t{media_path}\n')
    return ("TLCPS-VISIT-1\tTopGearCPS\n" + "".join(records)).encode("ascii")


def resolve_override_source(source, source_package):
    if source.is_file():
        return source
    for root in (FILES / "staged-rc5/mediaoverride", FILES / "runtime-test/mediaoverride"):
        try:
            relative = source.relative_to(root)
        except ValueError:
            continue
        candidate = source_package / "media" / "mediaoverride" / relative
        if candidate.is_file():
            return candidate
    raise FileNotFoundError(source)


def build(stock_database, installed_profiles, source_package=SOURCE, output=TARGET):
    source_package = Path(source_package)
    output = Path(output)
    if output.exists():
        raise FileExistsError(output)
    media = source_package / "media"
    report = json.loads((media / "media.json").read_text())
    legacy_sql = (source_package / "registration.sql").read_text(encoding="utf-8-sig")
    legacy_race_lines = (
        'AND NOT EXISTS (SELECT 1 FROM Events WHERE Id = 900000',
        'AND NOT EXISTS (SELECT 1 FROM Races WHERE Id = 900000',
        'AND EXISTS (SELECT 1 FROM MiniCareers WHERE Id = 10)',
        'AND EXISTS (SELECT 1 FROM CareerEventTypes WHERE id = 1)',
        'AND EXISTS (SELECT 1 FROM RaceParticipants WHERE GroupId = 3200)',
        'INSERT OR IGNORE INTO "Events"',
        'INSERT OR IGNORE INTO "Races"',
    )
    base_sql = "\n".join(line for line in legacy_sql.splitlines()
                         if not line.lstrip().startswith(legacy_race_lines))
    extra_registration = FILES / "registration.sql"
    extra_sql = extra_registration.read_text(encoding="utf-8") if extra_registration.is_file() else ""
    sql = (base_sql + "\n" + extra_sql +
           "\n" + SOLO_SQL.read_text(encoding="utf-8")).encode()
    with sqlite3.connect(stock_database.resolve().as_uri() + "?mode=ro", uri=True) as stock:
        with sqlite3.connect(":memory:") as test:
            stock.backup(test)
            test.executescript(sql.decode("utf-8-sig"))
            assert test.execute(
                "SELECT NumberOfAIDrivers, NumLaps, RaceModeId, Route, MediaTrack "
                "FROM AnthemEventRaces JOIN Tracks ON Tracks.id = TrackId "
                "WHERE AnthemEventRaceId = 90750"
            ).fetchone() == (1, 1, 0, 5075, 10000)
            assert test.execute(
                "SELECT AIPlayers.Name, CarId FROM AnthemEventParticipants "
                "JOIN AIPlayers ON AIPlayers.Id = AnthemEventParticipants.AIPlayerId "
                "JOIN Data_Car ON Data_Car.Id = AnthemEventParticipants.CarId "
                "WHERE AnthemEventId = 90750"
            ).fetchall() == [("_&2149449726", 1490)]
            assert test.execute(
                "SELECT NumberOfAIDrivers, NumLaps, RaceModeId, TrackId, Route, MediaTrack "
                "FROM AnthemEventRaces JOIN Tracks ON Tracks.id = TrackId "
                "WHERE AnthemEventRaceId = 90751"
            ).fetchone() == (0, 1, 36, 10076, 5076, 10000)
            fixed_car = test.execute(
                "SELECT * FROM EventCars WHERE AnthemEventId = 90751"
            ).fetchone()
            assert fixed_car[1:4] == (2164, 0, 0) and all(part == -1 for part in fixed_car[4:])
            assert test.execute(
                "SELECT COUNT(*) FROM AnthemEventParticipants WHERE AnthemEventId = 90751"
            ).fetchone() == (0,)
            assert test.execute(
                "SELECT B.CarId, B.Destination FROM BucketListChallenges B "
                "JOIN BucketLists L ON L.ListId = B.ListId "
                "WHERE L.MediaTrack = 10000 AND B.ListId = 7 AND B.SlotId = 63 "
                "AND B.ChallengeId = 77"
            ).fetchall() == [(2164, "283.04,0.23,220.75")]
            assert test.execute(
                "SELECT COUNT(*) FROM BucketListChallenges B "
                "JOIN BucketLists L ON L.ListId = B.ListId WHERE L.MediaTrack = 10000"
            ).fetchone() == (1,)
            for table in ("Events", "Races"):
                query = f"SELECT * FROM {table} WHERE Id = 900000"
                assert test.execute(query).fetchall() == stock.execute(query).fetchall()

    shutil.copytree(source_package, output)
    target_media = output / "media"
    route_source = FILES / "Route5075.nt"
    if not route_source.is_file():
        route_source = media / "mediaoverride/tracks/TopGearCPS/trackroutes/Route5075.nt"
    if not route_source.is_file():
        raise FileNotFoundError(route_source)
    for relative, source in (
        ("trackroutes/Route5075.nt", route_source),
        ("trackroutes/Route5076.nt", route_source),
    ):
        path = Path(report["override_relative_path"]) / relative
        destination = target_media / path
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, destination)
        logical = "tracks\\TopGearCPS\\" + relative.replace("/", "\\")
        record_media_file(report, path, destination, logical)
    for logical, source in GLOBAL_MEDIA_OVERRIDES:
        source = resolve_override_source(source, source_package)
        relative = Path("mediaoverride") / Path(logical.replace("\\", "/"))
        destination = target_media / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, destination)
        record_media_file(report, relative, destination, logical)
    visit = output / "visit"
    visit_report = json.loads((visit / "visit.json").read_text())
    flow_rel = f'stateflow/{visit_report["lifecycle_namespace"]}.xml'
    flow_path = visit / "mediaoverride" / flow_rel
    flow = ET.parse(flow_path).getroot()
    entity_rel = f'EntityModel/entities_{visit_report["lifecycle_namespace"]}_native_race.xml'
    entity_path = visit / "mediaoverride" / entity_rel
    static_rel = entity_rel.replace("_native_race.xml", "_static_route.xml")
    static_path = visit / "mediaoverride" / static_rel
    static_group = ET.parse(static_path).getroot()
    postrace = ET.fromstring(ET.tostring(static_group))
    postrace_logical = "EntityModel\\entities_trackloadercps_postrace.xml"
    postrace_relative = Path("mediaoverride") / postrace_logical.replace("\\", "/")
    postrace_path = target_media / postrace_relative
    previous_postrace = ET.parse(postrace_path).getroot()
    startup = previous_postrace.find("entity[@id='free_roam_start']")
    if startup is None:
        raise ValueError("Verified post-race free-roam startup entity is missing")
    postrace.append(startup)
    ET.indent(postrace, space="  ")
    atomic_write(postrace_path, ET.tostring(postrace, encoding="utf-8", xml_declaration=True))
    record_media_file(report, postrace_relative, postrace_path, postrace_logical)
    catalog = target_media / report["catalog_name"]
    atomic_write(catalog, media_catalog(
        report["media_name"], report["files"],
        extra_paths={logical for logical, _ in GLOBAL_MEDIA_OVERRIDES}))
    report["catalog_sha256"] = digest(catalog)
    atomic_write(target_media / "media.json", (json.dumps(report, indent=2) + "\n").encode())
    signup = flow.find('state[@id="power_lap_signup"]')
    if signup is None:
        signup = ET.SubElement(flow, "state", id="power_lap_signup")
    if not any(node.get("state") == "global.ai_spawning_disable_and_wait"
               for node in signup.findall("node")):
        signup.insert(0, ET.Element("node", state="global.ai_spawning_disable_and_wait"))
    signup_load = next((node for node in signup.findall("node")
                        if node.get("state") == "global.load_entity_group"), None)
    if signup_load is None:
        signup_load = ET.SubElement(signup, "node", state="global.load_entity_group")
    signup_load.set("entity_group_file", entity_path.stem)
    signup_load.set("allow_replace_if_group_exists", "true")
    signup_load.set("wait_for_state_machine_exit", "false")
    race_group = ET.Element("entity_group", id="trackloadercps_power_lap")
    racer = ET.SubElement(race_group, "entity", id="power_lap_race")
    flow_component = ET.SubElement(racer, "component", type="GameStateMachineComponent", id="race_activation_flow")
    ET.SubElement(flow_component, "property", id="TargetFlow", value="race_trigger_activation.root")
    ET.SubElement(flow_component, "property", id="Autostart", value="true")
    ET.SubElement(racer, "component", type="RaceOptionsComponent", id="race_options")
    options = ET.SubElement(racer, "component", type="CareerRaceOptionsComponent", id="career_race_options")
    ET.SubElement(options, "property", id="EventRaceId", value="90750")
    for component_id, filename in (
        ("FreeroamActivate", "RaceActivation.xml"),
        ("car_loading_cutscene", "car_loading_01.xml"),
    ):
        cutscene = ET.SubElement(racer, "component", type="CutsceneComponent", id=component_id)
        ET.SubElement(cutscene, "property", id="FileName", value=filename)
    solo_signup = ET.SubElement(flow, "state", id="solo_power_lap_signup")
    ET.SubElement(solo_signup, "node", state="bucket_list_activation.hide_prompt")
    ET.SubElement(solo_signup, "node", state="global.ai_spawning_disable_and_wait")
    solo_entity_rel = "EntityModel/entities_trackloadercps_solo_power_lap.xml"
    solo_entity_path = visit / "mediaoverride" / solo_entity_rel
    ET.SubElement(solo_signup, "node", state="global.load_entity_group",
                  entity_group_file=Path(solo_entity_rel).stem, allow_replace_if_group_exists="true",
                  wait_for_state_machine_exit="false")
    solo_race_group = add_solo_race_flow(flow, race_group)
    updates = ((flow_rel, flow_path, flow), (entity_rel, entity_path, race_group),
               (solo_entity_rel, solo_entity_path, solo_race_group),
               (static_rel, static_path, static_group))
    for relative, path, tree in updates:
        ET.indent(tree, space="  ")
        atomic_write(path, ET.tostring(tree, encoding="utf-8", xml_declaration=True))
        row = next((row for row in visit_report["files"]
                    if Path(row["media_path"]) == Path(relative)), None)
        if row is None:
            row = {"path": str(Path("mediaoverride") / relative),
                   "media_path": relative.replace("/", "\\")}
            visit_report["files"].append(row)
        row.update(sha256=digest(path), bytes=path.stat().st_size)
    visit_catalog = visit / "media.catalog"
    atomic_write(visit_catalog, render_visit_catalog(visit_report))
    visit_report["catalog_sha256"] = digest(visit_catalog)
    atomic_write(visit / "visit.json", (json.dumps(visit_report, indent=2) + "\n").encode())
    sql_path = output / "registration.sql"
    atomic_write(sql_path, sql)
    ini_path = output / "track.ini"
    ini = ini_path.read_text(encoding="utf-8-sig")
    ini, count = re.subn(r"^Version\s*=.*$", "Version = 0.7.8-dev", ini, flags=re.M)
    assert count == 1
    for key, sha in [("CatalogSha256", report["catalog_sha256"]),
                     ("VisitCatalogSha256", visit_report["catalog_sha256"]),
                     ("RegistrationSha256", digest(sql_path))]:
        ini, count = re.subn(rf"^{key}\s*=.*$", f"{key} = {sha}", ini, flags=re.M)
        assert count == 1
    atomic_write(ini_path, ini.encode())
    profiles = output.parent / "TrackLoaderMapProfiles"
    profiles.mkdir()
    for profile in ("MapProfileHud.xml", "MapProfilePauseMenu.xml", "MapProfileTest.xml"):
        path = installed_profiles / profile
        source = path.read_text(encoding="utf-8-sig")
        if ET.fromstring(source).find(".//Group[@name='dunsfold_power_lap']") is not None:
            atomic_write(profiles / profile, source.encode("utf-8"))
            continue
        pattern = r'<Group name="campaign_events_circuit">.*?</Group>'
        match = re.search(pattern, source, re.S)
        circuit = ET.fromstring(match.group())
        circuit.set("name", "dunsfold_power_lap")
        for size in circuit.findall(".//DynamicSize"):
            size.set("value", f'{float(size.get("value")) / 2:g}')
        for existing_filter in circuit.findall("Filter"):
            circuit.remove(existing_filter)
        ET.SubElement(circuit, "Filter", tag="type", value="dunsfold_power_lap")
        ET.indent(circuit, space="  ", level=2)
        source = source[:match.end()] + "\n    " + ET.tostring(circuit, encoding="unicode") + source[match.end():]
        ET.fromstring(source)
        atomic_write(profiles / profile, source.encode("utf-8"))
    print(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stock-database", type=Path, required=True)
    parser.add_argument("--map-profiles", type=Path, required=True)
    parser.add_argument("--source-package", type=Path, default=SOURCE)
    parser.add_argument("--output", type=Path, default=TARGET)
    args = parser.parse_args()
    build(args.stock_database, args.map_profiles, args.source_package, args.output)
