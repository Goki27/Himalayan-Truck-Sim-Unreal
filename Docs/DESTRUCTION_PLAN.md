# Destruction of roadside props (producer order 6 Dec 2026)

Producer: "any crate, any stall: if our truck hits it we want real-life destruction, it should happen like it can happen in real." This is a core feature for an award-level driving game, so it is built on the mechanics of the hit, not on a canned animation.

## How a hit is decided (built, tested: `World/Core/HtsDestruct.*`, `Tests/WorldCore/Test_Destruct.cpp`)
- Two bodies close at a speed. The energy the prop absorbs is `E = 1/2 * mu * v^2 * (1 - e^2)` with the reduced mass `mu = mi*mp/(mi+mp)` and the prop's restitution `e`.
- `E` against the prop's own energies (`Data/Destruct/props.json`): below the topple energy nothing happens; topple energy: the prop falls over; from half the break energy: some of its pre-fractured pieces break loose (more with more energy); at the break energy: every piece is released.
- The truck loses `mp*v*(1+e)/(mi+mp)` of speed: a 60 kg crate stack costs an 8 t truck about 0.1 m/s, a 300 kg stall costs more, a 2 t masonry shrine is a real obstacle.
- Hostile inputs (NaN, negative, infinite speed, zero mass, a broken props file) never give a NaN energy or a crash (tests).

## Honest status of the numbers
Every number in `props.json` is a DESIGN VALUE (labelled in each entry). Risk: too tough = props feel like cardboard in reverse, too fragile = every touch is a mess. To calibrate: (1) pick real references (USDA Wood Handbook for timber strength, frangible sign-post crash tests, NHAI / IRC practice for breakaway posts), (2) drop tests in the engine with a real mass dropped from a known height onto each prop, compare the break height with the energy in the file, (3) a short video comparison of a real crate or stall being hit. Until then the file says "design value".

## What is still to build (in this order)
1. **Models into the engine.** The producer's Meshy models are filed in `HimalayanTruckSim 5.9/AssetDrop/040..049` (glb: tea stall, bus shelter, shrine, sacks, crates, tarp load, cab garland, cow, dog, rock pile). They need: import, scale to real size (a crate about 0.5 m), a collision hull, a cleaned material, then licence check (Meshy output terms) before shipping.
2. **Pre-fracture in Blender** (one fracture recipe per material, `Tools/blender/`): wood = planks and slats along the grain, tin = bent sheets, masonry = chunks, sacks = a slumped heap, rocks = pieces. Pieces are named `<prop>_p01..pNN` so `pieces` in the file matches the mesh.
3. **`AHtsBreakableProp`** (engine glue): the intact mesh while untouched; on a vehicle hit (the truck body's contact impulse, mass and closing speed) it calls `HtsDestruct::Resolve`, then swaps to the piece meshes as simulated bodies with the given speed in a cone away from the impactor, and the truck feels the speed loss. Topple = the intact mesh simulated as one body.
4. **Budget** (Docs/PERFORMANCE.md): at most N live debris bodies in the world, oldest pieces sleep then fade after about 30 s, far pieces are never simulated, Nanite on intact meshes. Measured on the laptop before it ships.
5. **Cargo crates on the truck** use the same rules (a hard stop breaks the load), tied to the damage and the job payment.
6. **Sound and dust**: wood crack, tin crash, stone thud per material (the SFX set), dust puff by material.
7. **Animals and people** are not destroyed (a hit on a cow or dog is a different system: braking, penalty, no gore); this plan covers objects only.

## Rules followed
Tests first (red, then green), plain-C++ core, design values labelled with their risk, no feature code that cannot be tested headless, the engine glue proven in a capture before it is called done.

## What the ten Meshy models are (inspected in Blender 6 Dec 2026)
Each file is one mesh of about 30,000 triangles (the bus shelter 29,113) with one material and three images (colour, normal, roughness or similar), and every model is scaled to the same 1.9 m on its longest side, so none has its real size yet: the tea stall (about 3 m), the shelter (about 3 m), the cow (about 1.8 m long) and the dog need their real size set by hand; a crate stack about 1 m, a sack stack about 1.2 m. 30 k triangles are fine as Nanite props, but a pre-fractured version needs a clean low-poly mesh per piece, so for the breakable props the plan is: keep the Meshy look as the texture source, re-model or retopologise the pieces in Blender.

## Tools installed 6 Dec 2026 (producer: "install these tools")
- **trimesh** (MIT, PyPI) in the system Python: first use measured the ten Meshy models: none is watertight (so a collision hull must be built, not taken from the mesh) and their volumes at the 1.9 m scale are 0.03 to 0.85 m3 (mass comes from real size and material density, not from this).
- **Rigify + GameRig** (GPL-2.0, github.com/Arminando/GameRig, v2.1) enabled in Blender 5.2 (rigs for animals and people later).
- **Blender MCP** was already connected.
- **Blender for Unreal Engine** (xavier150, GPL-3.0): its 4.4.8 release and its main branch both fail to load in Blender 5.2 (extension-package check), so it is NOT installed; our own Blender export scripts (`Tools/blender`) stay the way into the engine until the add-on supports 5.2.
- Not installed: the other repositories of the list were given with cut links; a Claude-skills repository would need a read-through of its code first.

## Blender tools installed 6 Dec 2026 (producer's list)
- Installed + enabled in Blender 5.2 (load test passed): BakeLab2 (GPL-3), animation retargeting (Mwni), DreamUV, Rigify, GameRig; trimesh via pip. Code vetted: no network/exec calls.
- 28 `blender-*` Claude skills from EL4CTEO/blender-skills (MIT) copied to the user skills folder after grep for network/exec (clean).
- Not installed: Blender For Unreal Engine (fails on Blender 5.2: not an extension package), Blender-for-Unity exporter (not needed), arjun988/blender-skills (a docs site, no skills), mrven Asset Creation Toolset (130 MB download still running; vet before install).

## Real rule (producer 6 Dec 2026, repeated): break only what breaks in real life
Loose props (crates, stalls, fences, shelters) break by energy; fixed things do not: `fixed: 1` in `props.json` (concrete barrier, roadside tree, boulder) means no debris at any speed, the truck loses its whole closing speed (+ small rebound) and that energy is for the truck's crash damage. Test `Destruct_AFixedObstacleNeverBreaksAndStopsTheTruck`; WorldCore 272/272. Shrine: breaks only at heavy-truck energy.

## Built 7 Dec 2026 (night): pre-fracture, debris budget, engine glue
- `Tools/blender/fracture/fracture.py`: Meshy GLB -> real size, bottom-centre origin, jittered box-grid cut (bisect + cap, UVs and material kept), pieces `<prop>_p01..pNN` + `<prop>_intact`, FBX + blend. Run: `blender -b -P fracture.py -- in.glb out/<prop> size_m nx ny nz seed`. Made (claude_temp/destruct/out): crate_stack 12 (1.0 m high), tea_stall 24 (3 m), bus_shelter 16, shrine 12 (1.6 m), sack_stack 8 (1.2 m), rock_pile 10. Risk: cuts ignore the real board / sack seams, pieces are 4-9k faces each (52k to 94k per prop), needs a LOD / simplify pass and a look in engine; meshes are non-watertight (hull must be built).
- `World/Core/HtsDebris.*` (3 tests): at most 64 loose pieces, oldest first, 30 s life, none simulated beyond 150 m (design values, measure).
- `World/HtsBreakableProp.*` (compiles, Build Succeeded 7 Dec): loose props overlap-only, hit judged from the vehicle's mass and closing speed -> `HtsDestruct::Resolve` -> topple (simulated whole) or pieces released in a cone with the computed speed, vehicle loses the computed speed; fixed props block. NOT yet proven in the engine: the pieces are not imported as UStaticMesh, no level actor, no capture.
- Open: FBX import of pieces (legacy importer), a test map with truck at speed hitting a crate stack, SFX and dust, cargo-crates-on-truck rules, Meshy licence check.

## Proven in the game 7 Dec 2026 (night)
- `hts.Break.Spawn <id> [ahead_m] [right_m]` puts a prop in front of the player, `hts.Break.Hit <speed_ms> [mass_kg]` hits every loose prop like a vehicle would (dev commands, `World/HtsBreakableProp.cpp`). The prop reads its meshes and piece offsets from its id (`/Game/HimalayanTruckSim/Props/Destruct/<id>/`, `Data/Destruct/pieces/<id>.json`).
- Real run (frames `claude_temp/destruct/run13/sheet.png`, log line `LogHtsBreak`): the 9.5 t empty truck at 6.0 m/s: energy 1030 J, ratio 2.58 -> Break, 12 pieces; at 2.7 m/s: ratio 0.52 -> one crate breaks loose; at 5.0 m/s: ratio 1.8 -> all 12. The pieces carry the Meshy wooden crate and apple texture, fly in a cone, tumble and rest on the verge, retired by the debris budget after 30 s.
- Import chain (headless, new files only): `fracture.py` (Blender) -> `import_pieces.py` (UnrealEditor-Cmd -run=pythonscript) -> `fix_materials.py` (master `M_HTS_DestructProp`, texture parameter defaults are REQUIRED or the material fails to compile) -> `bind_mats.py` (the FBX pieces came without their material: slot 0 was WorldGridMaterial, grey).
- Not proven yet: the truck itself driving into a prop at speed (the overlap path of the actor, seen at 5-10 m/s in earlier runs: log lines only, the chase camera hides the crate), the truck slowdown value, sounds, dust, the other five props in the level, collision hulls of the tall props, LOD / Nanite for 4-9k-face pieces.
