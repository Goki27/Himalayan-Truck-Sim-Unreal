# AI traffic - which system (research 2026-10-18)

The producer asked us to compare github.com/mrlordkaj/UrbanTraffic and github.com/MediaCBL/TrafficSystem against what else exists.
Nothing was downloaded. Fab pages block automated reads, so Fab figures come from Docs/UNREAL_EVALUATION.md.

| Option | Licence | UE | Lanes | Left-hand | Verdict |
|---|---|---|---|---|---|
| mrlordkaj/UrbanTraffic | MIT | UE4 only (PhysXVehicles, gone in UE5); 1 commit, 2020 | node text files | no | reject: dead, physics-steered, no right of way |
| MediaCBL/TrafficSystem | **no licence** ("internal / project-specific") | UE5, Feb 2026, 0 stars | hand-placed splines | no | reject: not legally usable; a toy (constant-speed spline followers) |
| Epic MassTraffic + ZoneGraph (City Sample) | Epic, UE-only | 5.0-5.6 sample; 5.8 PCG City Sample has no traffic | ZoneGraph | possible via lane data, junction code unverified | no: experimental, upgrade crashes, no overtaking into the oncoming lane, no single-lane give-way |
| CARLA Traffic Manager | MIT | needs the CARLA server / engine fork | OpenDRIVE | unclear | reference only |
| ZeshanRasul/TrafficSimulationPlugin | MIT | 5.8, Aug 2026 prototype | spline lanes | **per-road driving side** | borrow the junction layer (connectors, conflict table, give-way) |
| HappySapeta/TrafficAI | MIT | 5.2+, 43 stars | own graph | no | borrow the near/far swap (instanced far, Chaos near) |
| City Traffic Pro (Fab) | paid $85 / $145, 4.93 stars | 5.5/5.6 | own splines | yes | fallback only (Blueprint, Chaos per car, no ghat give-way) |

## Decision: port our Unity traffic brain to C++, fed by lanes baked from RoadBuilder
The Unity brain (D:/HimalayanTruckSim/Assets/_MAIN_DoNotDelete/HimalayanTruckSim/Scripts/Traffic, ~3,400 lines, 31 edge-case
tests + fuzz) already does what defines this game and no plugin has:
- road coordinates (distance along, sideways offset), left-hand driving, IDM following, sight-limited overtaking with abort
- single-lane ghat meetings: squeeze to the verge (never the cliff), uphill priority, lay-bys, the column reverses,
  escalation up to an out-of-sight respawn, deadlock check
- horns, personalities, the player as a normal road user, physics only after a hard hit, a spawn window around the player
- gaps: no junction network, no signals, no bus stops

Plan:
1. Editor bake (C++): every ARoadActor's driving + shoulder lanes sampled every ~2 m (centre, heading, grade, widths,
   curvature, sight distance, verge vs cliff from the landscape) + junction connector lanes -> one always-loaded
   `UTrafficNetwork` data asset (traffic never waits on World Partition streaming).
2. Port the pure logic first (road model, passing places, meeting director, following, overtaking); the 31 tests + fuzz
   become UE Automation tests and must pass before visuals.
3. New junction layer (connectors, conflict table, main-road priority, left-hand rules: right turns cross oncoming
   traffic), adapted from ZeshanRasul's MIT plugin.
4. `UTrafficSubsystem`: pooled kinematic actors spawned out of sight on loaded cells, fixed 20-30 Hz sim + interpolation,
   instanced far / actors near, Chaos only after contact.
5. Bus career: bus stops baked as tagged positions; the brain already treats a stop mark as a standing vehicle, add dwell.

Risks: the junction layer is new code; port size; RoadBuilder lane/junction data after our 5.8 port needs a check; the
verge/cliff bake needs regions loaded; long trucks on 14 m hairpins (keep front/rear axle tracking); Chaos on many AI
cars would break 60 fps. Fallback if the port slips past the trailer: City Traffic Pro, time-boxed, NH/SH only.

Sources: the two repos + GitHub API; github.com/Mccrae15/City-Sample (Plugins/Traffic); github.com/Myxcil/MassTraffic-Test;
dev.epicgames.com/documentation/unreal-engine/city-sample-pcg-for-unreal-engine; carla.readthedocs.io (adv_traffic_manager);
github.com/carla-simulator/carla/issues/9852; github.com/ZeshanRasul/TrafficSimulationPlugin; github.com/HappySapeta/TrafficAI;
fab.com/listings/b4aedd9f-2ca9-499d-b283-0d9864520a0d; forums.unrealengine.com/t/lyoshko-city-traffic-pro/2533887.
