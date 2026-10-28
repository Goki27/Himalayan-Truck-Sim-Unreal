# Dash gauges of the three drivable trucks (for driving the needles from the sim)

Source: the `gauges` list of `D:\HimalayanTruckSim\Assets\_MAIN_DoNotDelete\HimalayanTruckSim\Art\Trucks\<Truck>\<Truck>_report.json` (Unity project, frozen) and `Scripts/Cockpit/DashGauges.cs`, which turned the same parts in Unity. Trucks: Kraz250 = `heavy_yak*`, Magirus290 = `heavy_markhor`, CT680 = `artic_monal`. The tables below are the numbers of the Unity reports (left-hand drive, cluster at y < 0); since 2026-10-28 the cabs are right-hand drive (`Docs/RHD_CABS.md`): `Data/Vehicles/cab_gauges.json` is made from the mirrored reports (`assets/trucks_rhd/<folder>/<folder>_report.json`), so every pivot y and every axis y of the tables changes sign there (cluster at y > 0).

## The rule (same as in Unity)
- A needle is the separate mesh `Gauge_<Name>`. Rest pose (as imported) = the value `min`. Angle = `sweep * clamp01((value - min) / (max - min))` degrees, turned about the dial normal (`axis`, pointing at the driver), **positive = clockwise as the driver sees it**. A negative sweep turns counter-clockwise (the CT680 tachometer).
- `rest_deg` and `mark0_deg` in the reports are where the needle was found in the model (information only; the rest pose is the zero of the angle).
- Pivot and axis below are in **vehicle space**: x forward, y right, z up, metres, origin on the ground at mid-wheelbase (the same space as the catalogue hubs). From the report's Blender numbers (x, y, z): vehicle = (-y, -x, z). In the imported art space (UE, cm) the same point is (x, -y, z) * 100. The Unity part had its origin on the pivot; check the pivot of the imported `Gauge_*` static mesh once (bounds centre vs. the pivot below) before rotating about the component origin.
- Mirrors keep the names `Mirror_L`, `Mirror_R`; steering wheel `Steering_Wheel`.

## Heavy Yak (Kraz250 art), axis (-0.960, 0.001, 0.281) for all
| Part | Channel | min | max | sweep deg | Pivot (x, y, z) m |
|---|---|---|---|---|---|
| Gauge_Speed | speed km/h | 0 | 120 | 245.8 | 2.675, -0.631, 1.965 |
| Gauge_Rpm | rpm | 0 | 3000 | 208.0 | 2.676, -0.466, 1.969 |
| Gauge_Air1 | air circuit 1 bar | 0 | 10 | 271.5 | 2.669, -0.083, 1.943 |
| Gauge_Air2 | air circuit 2 bar | 0 | 10 | 271.5 | 2.669, 0.095, 1.943 |
| Gauge_Temp | coolant degC | 40 | 120 | 94.8 | 2.663, -0.741, 1.923 |
| Gauge_Fuel | fuel fraction | 0 | 1 | 74.8 | 2.663, -0.349, 1.922 |
| Gauge_Oil | oil pressure bar | 0 | 10 | 74.8 | 2.663, -0.835, 1.922 |
| Gauge_Amp | battery current A | -50 | 50 | 74.8 | 2.663, -0.254, 1.922 |

## Heavy Markhor (Magirus290 art), axis (-0.799, 0, 0.602)
| Part | Channel | min | max | sweep deg | Pivot (x, y, z) m |
|---|---|---|---|---|---|
| Gauge_Speed | speed km/h | 0 | 120 | 266.16 | 1.916, -0.578, 1.974 |
| Gauge_Rpm | rpm | 0 | 3000 | 180.12 | 1.939, -0.412, 1.994 |
| Gauge_Air | air bar | 0 | 9 | 247.22 | 1.892, -0.468, 1.931 |
| Gauge_Temp | coolant degC | 61.1 | 120 | 68.46 | 1.893, -0.752, 1.931 |
| Gauge_Temp2 | oil temperature degC | 61.8 | 120 | 67.69 | 1.893, -0.673, 1.931 |
| Gauge_Fuel | fuel fraction | 0.026 | 1 | 84.94 | 1.950, -0.752, 2.007 |
| Gauge_Oil | oil pressure bar | -0.104 | 4 | 93.68 | 1.950, -0.675, 2.007 |

## Articulated Monal (CT680 art), axis (-0.944, 0, 0.330) (axle / boost / suspension group: (-0.838, -0.181, 0.514))
Every gauge sweeps 225.2 degrees except the speedometer and tachometer, which share one pivot (1.879, -0.482, 2.135).
| Part | Channel | min | max | sweep deg | Pivot (x, y, z) m |
|---|---|---|---|---|---|
| Gauge_Speed | speed km/h | 0 | 137 | 174.7 | 1.879, -0.482, 2.135 |
| Gauge_Rpm | rpm | 0 | 2500 | -95.2 (counter-clockwise) | 1.879, -0.482, 2.135 |
| Gauge_Air1 | air 1 bar | 0 | 10.342 | 225.2 | 1.876, -0.314, 2.134 |
| Gauge_Air2 | air 2 bar | 0 | 10.342 | 225.2 | 1.858, -0.313, 2.083 |
| Gauge_Water | coolant degC | 60 | 126.67 | 225.2 | 1.866, -0.600, 2.108 |
| Gauge_Fuel | fuel fraction | 0 | 1 | 225.2 | 1.866, -0.365, 2.108 |
| Gauge_Oil | oil pressure bar | 0 | 6.895 | 225.2 | 1.886, -0.600, 2.163 |
| Gauge_EngOil | engine oil temperature degC | 37.78 | 148.89 | 225.2 | 1.876, -0.651, 2.134 |
| Gauge_Trans | transmission temperature degC | 37.78 | 148.89 | 225.2 | 1.858, -0.651, 2.083 |
| Gauge_Volts | battery volts | 10 | 16 | 225.2 | 1.886, -0.365, 2.163 |
| Gauge_FrAxle | front axle temperature degC | 37.78 | 148.89 | 225.2 | 1.755, -0.019, 2.176 |
| Gauge_RrAxle | rear axle temperature degC | 37.78 | 148.89 | 225.2 | 1.735, 0.071, 2.176 |
| Gauge_Boost | turbo boost bar | 0 | 4.826 | 225.2 | 1.715, 0.164, 2.176 |
| Gauge_Susp | rear suspension air bar | 0 | 10.342 | 225.2 | 1.695, 0.256, 2.177 |

Needles that have no sim value yet (Amp, Temp2, Volts, axle temperatures, boost) stay at rest.

## Cab props cleaned 2026-10-27 (nothing real in the cab)
`Tools/blender/truck_cab_clean.py` paints over the flag, the radio's printed name, the navigation device's app icons, the phone's maker name, the lap timer's logo (Kraz250 accessories atlas and its twin) and the licence plates (Kraz250 frame, Magirus290 cab) in the textures; the meshes, UVs, gauge / steering / mirror parts and their names are untouched. Cleaned PNGs: `claude_temp/out/truck_cab/<Truck>/<asset name>.png`, applied to the Content textures by an `-Replace` import in an editor slot.
