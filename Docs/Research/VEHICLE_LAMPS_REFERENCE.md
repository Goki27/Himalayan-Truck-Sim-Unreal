# Vehicle lamps: where every number comes from

The player's lamps (`Plugins/HtsTraffic/Source/HtsTrafficCore/Public/HtsLamps.h`, engine side `UHtsVehicleLampsComponent`, glue in
`AHtsTruckPawn::Tick`). India's lighting rules (AIS-008 installation, AIS-012 lamps, CMVR rule 102 for the flash rate) follow these UNECE
regulations, so the UNECE texts are the primary sources. Read 2026-10-27 from the EUR-Lex publications of the UN regulations:
R48 (OJ L 14, 16.1.2019, CELEX 42019X0057), R112 (OJ L 250, 22.8.2014, CELEX 42014X0822(02)), R7 (OJ L 148, 12.6.2010, CELEX
42010X0612(01)), R6 (OJ L 213, 18.7.2014, CELEX 42014X0718(01)).

| What | Value in the game | Source | Test |
|---|---|---|---|
| Automatic dipped beam on | under 1,000 lux, at once | R48 Annex 13 (ON within 2 s) | `Lamps_TheAutomaticDippedBeamFollowsR48Annex13` |
| Automatic dipped beam off | over 7,000 lux for more than 5 s | R48 Annex 13 (OFF after 5 .. 300 s) | same |
| Between 1,000 and 7,000 lux | stays as it was | R48 Annex 13 ("manufacturer's discretion") | same |
| Lux on the sky's daylight scale | 1,000 lux = 0.631, 7,000 lux = 0.842 | the sky's `DaylightFromSceneLux` (3 .. 30,000 lux, log) | `Lamps_TheDaylightScaleIsTheSkys` |
| Fog switches the dipped beam on | visibility under 300 m | R48 6.2.7.7 allows it; 300 m is the traffic's level (**design value**) | `Lamps_FogAndNightNeedNoSwitch` |
| Automatic beam needs the ignition; the hand switch does not | | R48 6.2.7.6 (automatic switching is a vehicle function) | same, `Lamps_TheSwitchAndTheMainBeam` |
| Position (tail) lamps with every headlamp | | R48 5.12 | `Lamps_PositionLampsBurnWithEveryHeadlamp` |
| Dipped beam stays on with the main beam | | R48 6.2.7.2 (may) | `Lamps_TheSwitchAndTheMainBeam` |
| Stop lamps | with the service brake (the sim's brake demand: pedal or hill hold), not without ignition | R48 6.7.7.1, 6.7.7.2 | `Lamps_StopLampsFollowTheServiceBrake` |
| Indicator flash | 90 a minute, half lit, first flash at once | R48 6.5.9 (90 +- 30, lit within 1 s, out within 1.5 s) | `Lamps_IndicatorsBlinkAsR48Asks` |
| Hazards without ignition | both sides | common practice (the hazard switch is live) | same |
| Dipped beam aim, lamp over 1.0 m | cut-off -1.75 % (1.0 deg) | R48 6.2.6.1.2: initial aim -1.5 .. -2.0 % | `Lamps_TheDippedBeamIsR112ClassBForLeftHandTraffic` |
| Dipped beam aim, lamp up to 1.0 m | cut-off -1.25 % (0.72 deg) | R48 6.2.6.1.2: initial aim -1.0 .. -1.5 % | same |
| Dipped beam shape | R112 class B, mirrored for left-hand traffic (India): a sharp cut-off, rising 15 deg on the kerb side (left); peak 20,000 cd just under it, 1.5 deg to the kerb | R112 6.2.4: 75L / 50L at least 10,100 cd, 50V at least 5,100, 25L / 25R at least 1,700, zone IV at least 2,500, zone I under twice 50L, B50R at most 350 cd, zone III at most 625 cd, points 1-8 for signs | same (every point checked) |
| Dipped beam flux | 652 lm a lamp | R37: an H4 dipped filament gives 1,000 lm; a halogen headlamp passes about half to most of it; R112 5.9: over 2,000 lm needs more | same |
| Dipped beam on the road (one lamp, 1.19 m up) | 10.7 lx at 10 m, 2.7 lx at 20 m, 0.55 lx at 35 m, 0.19 lx at 50 m; the cut-off meets the road at about 70 m (the R112 shape); drawn by the spots, both lamps: 48 lx at 10 m, 6.1 lx at 20 m, 0.36 lx at 50 m, 1.2 lx on the verges 5 m aside at 15 m (LAMPLUX line) | follows from the above (horizontal illuminance at a grazing angle) | `Debug_TheBeamsInNumbers` (prints) |
| Main beam | a 75,000 cd lobe on the horizon (3.2 deg across, 1.8 deg up and down) over the dipped beam; 1,478 lm | R112 6.3.3 class B: Imax 40,500 .. 215,000 cd, H-2.5 at least 20,300 (55,000 here), H-5 at least 5,100 (22,000 here); R48 6.2.7.2 the dipped beam may stay on | `Lamps_TheMainBeamIsR112ClassB` |
| Both main beams together | 150,000 cd | R48 6.1.9.1: at most 430,000 cd | same |
| How the beam is drawn | since 28 Oct (the producer: "a 1 m pencil", one round cone pitched 5.7 deg down) five round spots a lamp (Hts::HeadlampSpots): the hot spot at each lamp (casts shadows; the main beam's 75,000 cd lobe in its place), the four wide spots once between the lamps at both lamps' intensity (no shadows): 6 lights. Fitted by `Debug_FitTheBeamSpots`. No light profile: the 27 Oct profile picture lit the whole fog | R112 class B for left-hand traffic at the points the eye and other drivers notice: B50R, BL, zone III (glare), 75L, 50L, 50V (reach), 25L / 25R (width), the 75R / 50R and zone I caps; plus +-20 deg of spread (**design value**, 600 cd at 3 deg down). Not met by round cones: R112's flat zone IV band (2,500 cd under the whole line: 1,000 here) and the sign light above the cut-off (points 1-8) | `Lamps_TheSpotBeamIsR112ClassBForLeftHandTraffic`, `Lamps_TheMainSpotBeamIsR112ClassB`, `Hts.Lamps.ThePlayersLampsBurnAtTheLenses` |
| Traffic beams | the nearest 4 lit vehicles to the truck (Hts::MaxTrafficBeamVehicles), two spots each at the front middle for both lamps (a 28,125 cd reach, a 6,600 cd 34.5 deg pool), no shadows; the others show their lamps only | the pair within B50R and zone III for two lamps, 50L / 50V reach (9,000 a lamp, **design value**), the road never over 100 lux; main chat 28 Oct: 2 spots each, the lot within 0.3 ms (GPU cost **not measured yet**) | `Lamps_TheTrafficBeamIsCheapAndDoesNotGlare`, `Hts.Traffic.LampsFollowTheLightAndTheBrakes` |
| Beam drawn out to | dipped 140 m, main 270 m | where the peak falls to about 1 lux (sqrt(I)) | same |
| Headlamp colour | 3,200 K | a halogen lamp (**design value**: the trucks are older, halogen) | same |
| Rear position lamp | 10 cd | R7 6.1.3.1, R1: 4 .. 17 cd | `Lamps_SignalLampsAreInTheirBands` |
| Stop lamp | 130 cd | R7 6.1.4.1, S1: 60 .. 260 cd | same |
| Front indicator | 400 cd | R6 6.1, category 1: 175 .. 1,000 cd | same |
| Rear indicator | 200 cd | R6 6.1, category 2a: 50 .. 500 cd | same |
| Signal lamps' lights | spots facing out of the vehicle, 10 deg down, full to 20 deg, none past 60 deg; drawn to 1 lux, at most 4 m (tail) and 6 m (stop, indicators) | R7 / R6 visibility angles; the radius is a **design value** (night picture of 27 Oct: an 8 m all-round light washed the scene red) | same |
| Head lens glow | the intensity 10 deg aside on the horizon over the lens area: dipped 157 cd, main 726 cd | a lens is seen from outside its beam (cameras, other drivers); Unreal's emissive is cd/m2 (Epic: "Using Physical Lighting Units") | `Lamps_TheLensGlowsAsSeenFromTheSide`, `Hts.Lamps.ThePlayersLampsBurnAtTheLenses` |
| Rear lens glow | intensity over lens area | same | same |
| Lamp positions | measured from the lens faces of each model | the models (`Hts.Lamps.Debug.ProbePlayerTruckLenses`) | `Hts.Lamps.LayoutMatchesTheLenses`, `Lamps_EveryDrivableTruckHasItsLampsWhereTheModelHasThem` |

## Not real yet (said plainly)

- The profile has 0.7 deg a texel up and down, so the cut-off is about that soft (a real one is sharper). The beam is drawn for a level
  truck: it pitches with the cab, which is real, but there is no headlamp levelling (R48 6.2.6.2).
- The lens discs glow the same seen from every side (now at the side-on intensity, so they no longer glare from behind).
- The CT680 (`artic_monal`) has no lamp material. Its headlamps are its flat lens faces. Its front indicators and rear lamps are
  estimates until the model gets sockets.
- No reversing lamp, no front position lamp, no side repeaters, no roof marker lamps (the Kraz has three amber ones), no trailer lamps.
- The Yak's rear indicator sits in the outer third of the three-part rear lamp, and the Markhor's shares its spot with the tail lamp:
  the model's one lamp material does not say which part of a lamp is which.
- Each headlamp light casts shadows. Their frame cost has to be read in Play (MegaLights is on for the project).
- The picture's exposure is the camera's (the sky session's auto exposure). The lights' units are candela throughout.
