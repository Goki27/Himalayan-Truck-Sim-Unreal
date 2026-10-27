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
| Dipped beam aim, lamp over 1.0 m | -1.75 % (1.0 deg) | R48 6.2.6.1.2: initial aim -1.5 .. -2.0 % | `Lamps_TheBeamsAreR112ClassB` |
| Dipped beam aim, lamp up to 1.0 m | -1.25 % (0.72 deg) | R48 6.2.6.1.2: initial aim -1.0 .. -1.5 % | same |
| Dipped beam on-axis intensity | 15,000 cd | R112 6.2.4 class B: 75R and 50R at least 10,100 cd, zone I under twice I(50R) | same |
| Dipped beam spread | full to 8 deg, none past 20 deg | R112: 25L / 25R (9 deg out) at least 1,700 cd (13,000 here) | same |
| Main beam | 75,000 cd, on the horizon, full to 2.5 deg, none past 10 deg | R112 6.3.3 class B: Imax 40,500 .. 215,000 cd, H-2.5 at least 20,300, H-5 at least 5,100 (48,000 here) | same |
| Both main beams together | 150,000 cd | R48 6.1.9.1: at most 430,000 cd | same |
| Beam drawn out to | dipped 120 m, main 250 m | where the light falls to about 1 lux (sqrt(I)) | same |
| Headlamp colour | 3,200 K | a halogen lamp (**design value**: the trucks are older, halogen) | same |
| Rear position lamp | 10 cd | R7 6.1.3.1, R1: 4 .. 17 cd | `Lamps_SignalLampsAreInTheirBands` |
| Stop lamp | 130 cd | R7 6.1.4.1, S1: 60 .. 260 cd | same |
| Front indicator | 400 cd | R6 6.1, category 1: 175 .. 1,000 cd | same |
| Rear indicator | 200 cd | R6 6.1, category 2a: 50 .. 500 cd | same |
| Signal lamps' light radius | to 1 lux, at most 8 m | cost (**design value**) | same |
| Lens glow | intensity / lens area, in cd/m2 | Unreal's emissive input is luminance in cd/m2 (Epic: "Using Physical Lighting Units") | `Hts.Lamps.ThePlayersLampsBurnAtTheLenses` |
| Lamp positions | measured from the lens faces of each model | the models (`Hts.Lamps.Debug.ProbePlayerTruckLenses`) | `Hts.Lamps.LayoutMatchesTheLenses`, `Lamps_EveryDrivableTruckHasItsLampsWhereTheModelHasThem` |

## Not real yet (said plainly)

- The engine's spot light is round. A real dipped beam has a sharp horizontal cut-off: above the horizon it may give at most 350 cd
  toward oncoming drivers (R112 B50L) and 625 cd in zone III. The round cone also lights above the horizon at full strength, so trees and
  oncoming cars get more light than in life. The fix is an IES profile or a light function with the cut-off.
- The lens discs glow the same seen from every side. A real lamp is far dimmer seen from the side or behind.
- The CT680 (`artic_monal`) has no lamp material. Its headlamps are its flat lens faces. Its front indicators and rear lamps are
  estimates until the model gets sockets.
- No reversing lamp, no front position lamp, no side repeaters, no roof marker lamps (the Kraz has three amber ones), no trailer lamps.
- The Yak's rear indicator sits in the outer third of the three-part rear lamp, and the Markhor's shares its spot with the tail lamp:
  the model's one lamp material does not say which part of a lamp is which.
- Each headlamp spot casts shadows. Their frame cost has to be read in Play (MegaLights is on for the project).
