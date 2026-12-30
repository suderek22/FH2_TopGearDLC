-- Second Dunsfold registration: fixed 2014 Lamborghini Huracan, no opponents.
CREATE TEMP TABLE "TrackLoaderCPS_SoloRegistrationGuard" (
    ok INTEGER NOT NULL CHECK (ok = 1)
);
INSERT INTO "TrackLoaderCPS_SoloRegistrationGuard" VALUES (
    EXISTS (SELECT 1 FROM Tracks WHERE id = 10075 AND MediaName = 'TopGearCPS' COLLATE NOCASE)
    AND NOT EXISTS (SELECT 1 FROM Tracks WHERE id = 10076 OR Route = 5076)
    AND NOT EXISTS (SELECT 1 FROM AnthemEvents WHERE AnthemEventId = 90751)
    AND NOT EXISTS (SELECT 1 FROM AnthemEventRaces WHERE AnthemEventRaceId = 90751)
    AND NOT EXISTS (SELECT 1 FROM EventCars WHERE AnthemEventId = 90751)
    AND EXISTS (SELECT 1 FROM BucketLists WHERE ListId = 7 AND MediaTrack = 10000)
    AND EXISTS (SELECT 1 FROM BucketListChallenges
                WHERE ListId = 7 AND SlotId = 63 AND ChallengeId = 77
                  AND Destination = '287.577,0.384,195.185')
    AND EXISTS (SELECT 1 FROM Data_Car WHERE Id = 2164 AND MediaName = 'LAM_Huracan_15')
);

INSERT INTO Tracks
    ("id", "DisplayName", "ShortDisplayName", "ShortDisplayNameAllCaps", "MediaName",
     "RibbonIndex", "ReverseIndex", "Length", "DefaultStartGridPositionsId", "FlyingStartPosId",
     "Logo", "LogoSmall", "IsRealWorld", "IsReverse", "IsHomespace", "Active", "MiniRibbonPath",
     "ContentId", "IsPurchased", "MPSortOrder", "MPPitProfile", "RibbonConfiguration",
     "CarsPerUniverse", "Renderable", "DriftScoreScalar", "StartLine", "FinishLine", "XMirror321",
     "IsInstalled", "EnvironmentId", "WinningsScalar", "QuickRaceLapCountKinect", "QuickRaceLapCount",
     "RichPresence", "SatImageName", "OnTrackFrictionScale", "DrivatarPointsPerLap",
     "DrivatarPointsMaxLaps", "CarouselPlacement", "RibbonImage", "MusicStartWaypoint",
     "MusicEndWaypoint", "RibbonImageFullScreen", "Route", "MediaTrack", "Description",
     "StrayWarningDistance", "StrayTeleportDistance", "UseCrossCountryAI")
SELECT
    10076, 'TOP GEAR POWER LAP', 'TOP GEAR POWER LAP', 'TOP GEAR POWER LAP', "MediaName",
    "RibbonIndex", "ReverseIndex", "Length", "DefaultStartGridPositionsId", "FlyingStartPosId",
    "Logo", "LogoSmall", "IsRealWorld", "IsReverse", "IsHomespace", "Active", "MiniRibbonPath",
    "ContentId", "IsPurchased", "MPSortOrder", "MPPitProfile", "RibbonConfiguration",
    "CarsPerUniverse", "Renderable", "DriftScoreScalar", "StartLine", "FinishLine", "XMirror321",
    "IsInstalled", "EnvironmentId", "WinningsScalar", "QuickRaceLapCountKinect", "QuickRaceLapCount",
    "RichPresence", "SatImageName", "OnTrackFrictionScale", "DrivatarPointsPerLap",
    "DrivatarPointsMaxLaps", "CarouselPlacement", "RibbonImage", "MusicStartWaypoint",
    "MusicEndWaypoint", "RibbonImageFullScreen", 5076, "MediaTrack",
    'Fixed-car solo circuit at DUNSFOLD AERODROME', "StrayWarningDistance",
    "StrayTeleportDistance", "UseCrossCountryAI"
FROM Tracks WHERE id = 10075 AND MediaName = 'TopGearCPS' COLLATE NOCASE;

INSERT INTO AnthemEvents (AnthemEventId, Name, Description, CareerStage, EventType, CampaignId, UnlockGroup)
VALUES (90751, 'TOP GEAR POWER LAP', 'LAMBORGHINI HURACAN', 1, 0, 0, 0);

INSERT INTO AnthemEventRaces
    (AnthemEventRaceId, AnthemEventId, "Order", NumberOfAIDrivers, TimeOfDayStart,
     TimeOfDayEnd, TrackId, NumLaps, RaceModeId, CustomWeather, WeatherPreset,
     WeatherEnvironmentWetness, WeatherPrecipitationLevel, UnpauseWeather,
     Radio1Track, Radio2Track, Radio3Track, Radio4Track, Radio5Track, Radio6Track,
     Radio7Track, Radio8Track, DifficultyMin, DifficultyMax, LoadBackToStart, HardcoreMode)
VALUES (90751, 90751, 0, 0, -1, -1, 10076, 1, 36, 0, 0, 0, 0, 0,
        '', '', '', '', '', '', '', '', 0, 1, 0, 0);

INSERT INTO EventCars
    (AnthemEventId, CarId, CarColour, CarTargetPI, CarPartEngine, CarPartDrivetrain,
     CarPartCarBody, CarPartMotor, CarPartBrakes, CarPartSpringDamper, CarPartAntiSwayFront,
     CarPartAntiSwayRear, CarPartTireCompound, CarPartRearWing, CarPartRimSizeFront,
     CarPartRimSizeRear, CarPartCamshaft, CarPartValves, CarPartDisplacement,
     CarPartPistonsCompression, CarPartFuelSystem, CarPartIgnition, CarPartExhaust,
     CarPartIntake, CarPartFlywheel, CarPartManifold, CarPartRestrictorPlate,
     CarPartOilCooling, CarPartSingleTurbo, CarPartTwinTurbo, CarPartQuadTurbo,
     CarPartSuperchargerCSC, CarPartSuperchargerDSC, CarPartIntercooler, CarPartClutch,
     CarPartTransmission, CarPartDriveline, CarPartDifferential, CarPartFrontBumper,
     CarPartRearBumper, CarPartHood, CarPartSideSkirts, CarPartTireWidthFront,
     CarPartTireWidthRear, CarPartWeightReduction, CarPartChassisStiffness, CarPartMotorParts)
VALUES (90751, 2164, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1);

UPDATE BucketListChallenges
SET CarId = 2164, Destination = '283.04,0.23,220.75'
WHERE ListId = 7 AND SlotId = 63 AND ChallengeId = 77;

DROP TABLE "TrackLoaderCPS_SoloRegistrationGuard";
