# Traffic vehicles: real numbers against the traffic table (2026-10-27)

Why: the producer's standing order (2026-10-27): "while building physics for the truck and the other vehicles, read real documentation and scientific sources and make sure everything is real life". This file gives, for every class of the traffic table (`Plugins/HtsTraffic/Source/HtsTrafficCore/Private/HtsVehicle.cpp`, `DefaultVehicleTypes`), the real vehicle its mesh comes from (`Data/Vehicles/catalogue.json`, field `source`), the real numbers with their sources, and a proposed value. The traffic-bodies session owns the table and the motion layer; nothing in the plugin was changed by this file.

**Method.** Web reading only, all read on 2026-10-27; the raw notes with every URL and quote are in `claude_temp/out/sources_traffic.md` (outside the repo). Tags: **P** primary (maker page / data sheet / gazette / regulator), **T** instrumented road test, **S** secondary (spec aggregator such as trucksbuses.com, cardekho.com, cars-data.com; they reprint maker sheets but are not the maker), **D** derived (arithmetic shown). Power-to-weight is the rated power over the mass of the row.

## 1. Legal speed caps (the AI must not exceed them outside expressways)

MoRTH notification S.O. 1522(E) (2018), "other roads" column: cars (M1) 70 km/h, buses (M2/M3) 60, goods vehicles (N) 60, motorcycles 60, three-wheelers 50 (S: verbatim reproduction of the gazette, https://www.scconline.com/blog/post/2018/04/17/speed-limit-notified-for-on-roads-vehicles-in-india/; the gazette PDF itself could not be read). IRC hill design speeds: mountainous NH 50/40 km/h ruling/minimum, steep terrain 40/30 (S, https://infralens.in/code/IRC-52-2019). Real goods-vehicle speeds on Himachal hill roads 10-20 and 20-40 km/h (S, news quote of the truck operators' federation, The Tribune 2016-12-14).

## 2. The table

Applied 2026-10-27 03:30 by the hill-traffic session (D65): every bold proposal below is in `DefaultVehicleTypes`, and `Tests/Test_Driver.cpp` (`Vehicles_TheTableCarriesTheSourcedNumbers`) pins each row to its source and every row to its legal cap. Not applied: the motorbike split (one Motorbike mesh, a Hayabusa; a commuter row comes with a commuter mesh), the trucks' legal 60 km/h (kept at 50 by the hill reality of section 1), the brakes (section 3: above the legal floors, no Indian test).

| Class (ours) | Ours: mass kg / vmax km/h / acc m/s2 / W/kg | Real reference (tag) | Proposed |
|---|---|---|---|
| Hatchback (Alto K10 / Alto 800 / Alto Works meshes) | 900 / 70 / 2.4 / 55 | Alto 800 kerb 732 kg, 35 kW (S); Alto K10 50.4 kW (P, marutisuzuki.com); 0-100 km/h 12.77 s (T, CarDekho); Alto Works 720 kg, 47 kW (S) | keep 900 kg, 55 W/kg, 70 km/h (legal) |
| SUV (Sonet / Seltos / Sportage meshes) | 2000 / 75 / 2.2 / 50 | Sonet kerb 1081 kg, 85 kW, 0-100 12.1 s (S / probable T); Seltos kerb 1480 kg, 85 kW, 0-100 11.7 s (S / probable T); Sportage (EU) kerb 1590 kg, GVW 2170 (S) | **1600 kg** (kerb + 2 occupants), **55 W/kg**, **70 km/h** (M1 legal cap; ours 75 is over it) |
| People carrier (Carens / Carnival) | 1900 / 75 / 2.0 / 45 | Carens 85 kW, 0-100 11.6 s (T, Autocar India); Carnival kerb 2206 kg (AU, S), 142 kW, 0-100 10.7 s (T) | 1900 kg as the class mix; **50 W/kg**; **70 km/h** |
| Van (Eeco / Carry meshes) | 1800 / 60 / 1.6 / 24 | Eeco kerb 920-940 kg, 52.7-59 kW (P / S); Carry/Every 840-920 kg, 36 kW (S) | **1200 kg** (laden), **40 W/kg** |
| Panel van (Transit / Savana / Crafter) | 2200 / 60 / 1.6 / 22 | kerb 2074-2313 kg, GVW 3266-3500 kg, 96-103 kW (S; Savana P via a GM release reprint) | **2800 kg** (part laden), **34 W/kg**, 60 km/h (N legal) |
| Shared van / minibus (Traveller mesh, ambulance) | 2800 / 60 / 1.6 / 25 | Force Traveller 3350: GVW 3965 kg, 115 hp (86 kW), 80 km/h, turning circle 13 m (S); kerb about 2970 kg (D) | **3500 kg**, **25 W/kg**, 60 km/h (M2 legal) |
| Mini truck "tempo" (Ace-class mesh) | 1800 / 55 / 1.5 / 20 | Tata Ace Gold: GVW 1670 kg, payload 750, 20 hp (14.9 kW), 60 km/h, gradeability 27.5 %, turning circle 8.6 m (S) | **1670 kg**, **9 W/kg**, 55 km/h, **acc 1.0** (D: 14.9 kW at the wheels can give 1.5 m/s2 only under 10 km/h) |
| Auto-rickshaw | 500 / 40 / 1.8 / 25 | Bajaj RE: kerb 362-398 kg, GVW 672-708 kg, 6.2-7.6 kW, gradeability 18-20 % (P, bajajauto.com); RE4S top speed 65 km/h (P) | **700 kg**, **11 W/kg**, **50 km/h** (3W legal cap), **acc 1.2** (D) |
| Motorbike (Hayabusa mesh) | 250 / 70 / 3.0 / 60 | commuter Hero Splendor+: kerb 112 kg, 5.9 kW (P) -> with a rider about 190 kg, 32 W/kg (D); the mesh's Hayabusa: 145 kW, about 265 kg wet, 0-60 mph 2.58 s (T, Cycle World 2008) | split the class: **commuter 190 kg / 32 W/kg** (Indian traffic), **sport 340 kg / 420 W/kg** (the mesh); both **60 km/h** legal |
| Scooter | 200 / 55 / 2.5 / 45 | Honda Activa 6G: kerb 106 kg, 5.77 kW (P via excerpt) -> with a rider about 180 kg, 32 W/kg | **180 kg**, **32 W/kg** |
| Medium truck (PV3S / LPT-class meshes) | 10000 / 50 / 0.8 / 8 | Tata LPT 1613: kerb 4500 kg (chassis-cab), GVW 16200, 101 kW, 80 km/h, gradeability 23 %, turning circle 16.8 m (S) | 10000 kg part laden, **10 W/kg**, 50 km/h |
| Goods truck / lorry (box / open lorry meshes) | 11000 / 50 / 0.8 / 8 | Tata LPT 1618: 131 kW, GVW 16200, 32.7 % (S); AL Ecomet 1615: 110 kW, GVW 16100 (S) | 11000-16000 kg (empty -> laden), **8-11 W/kg** at the mass, 60 km/h legal (hill reality 20-40) |
| Army truck (ZIL-130 mesh) | 9000 / 45 / 0.8 / 9 | ZIL-130: kerb 4300 kg, payload 6000, 110 kW (S); Stallion Mk IV: GVW 14750, 134 kW (P, ashokleyland.com) | **10500 kg** (ZIL laden), **10 W/kg** |
| Hill bus / old bus | 12000 / 55 / 0.9 / 11 | AL Viking 160: GVW 16200, 118 kW, 20 %, 80 km/h, turning circle 16.3-22.1 m (S); Tata LP 1512: GVW 16200, 101 kW, 21 % (S); bodied unladen weight NOT FOUND (about 9-10.5 t, no source) | **13000 kg** (part load), **8.5 W/kg**, **60 km/h** (M3 legal) |
| Fuel tanker | 16000 / 45 / 0.7 / 7 | Tata LPT 2518: GVW 25000, 132 kW, 26 %, 80 km/h, turning circle 20.5 m (S) | **25000 kg laden** (a tanker on its way up is full), **5.3 W/kg** |
| Road roller | 8000 / 18 / 0.6 / 6 | HAMM HD 90 VV: 9655 kg, 100 kW, transport 0-12 km/h, working 0-6 (P, wirtgen-group.com); Dynapac CC2200: 0-12 km/h (P via excerpt) | **9600 kg**, **12 km/h**, 10 W/kg |
| Sedan, Tourist car, Hill taxi, Pickup | (as is) | no mesh in the game is of these classes: no real model to check against | design values (risk) |

## 3. Braking and centre of gravity

- Braking floors: cars UN R13-H, mean fully developed deceleration about 6.43 m/s2 (S summary); heavy vehicles (M3/N3) UN R13 type-0 5.0 m/s2 (see `TRUCK_PHYSICS_REFERENCE.md` section 6). Our "max brake" 7.5 (cars) and 5.5 (heavy) sit above the legal floors: a modern car on dry asphalt does 8-10 m/s2 (no instrumented Indian test found). **No instrumented braking distance for any listed Indian model was found** (risk).
- Centre of gravity height (class values, D): car 0.46 m, SUV 0.68 m, van 0.77 m from NHTSA's static stability factors (DOT HS 809 868: cars 1.41, SUVs 1.17, vans 1.12, P via excerpt) and the tracks of the meshes' real models; laden trucks 1.7-2.0 m from the FHWA rollover thresholds (0.36-0.40 g, P) with 20-30 % compliance loss; buses 1.1-1.3 m (the 35 degree tilt rule bounds it at 1.35 m).

## 4. Not found (risks)

Unladen weight of a bodied Indian bus; Ecomet kerb; Indian kerb / GVW of the Carens and Carnival; Eeco GVW; Traveller and Winger kerb (derived only); every instrumented braking distance; truck, bus and three-wheeler acceleration tests; tested 0-60 of the Splendor; a primary 2026 Sportage sheet; L&T roller data; measured CG heights of Indian buses and trucks; state hill-road speed notifications; the IRC:52 / SP:48 text itself.
