# Cab fixes of the drivable trucks: runbook for one editor slot (2026-10-27)

Producer's cab picture (Yak, 11 km/h): hazy glass, flags / radio / GPS / clock still on the dash, wheel looks big, dial faces dark. Everything below is prepared; the slot is about 10 minutes.

## 1. Cab textures (props, plates): 2 minutes, editor CLOSED
- `bash scratch/run_import_cab.sh main` imports `assets/indian/_ready/truck_cab_textures.tsv` (16 rows) with `-Replace` into the main project (log `scratch/import_cab.log`, expect "16 imported, 0 failed"). The same script with `private` (default) was run today: 16 / 16, 3 s.
- The editor must be closed: the textures are loaded in it. Start the editor again, nothing else to assign (same asset names, the materials keep pointing at them).
- If the physics session's folder rename (Kraz250 to Yak, Magirus290 to Markhor, CT680 to Monal) ran first: change the destination column of the tsv to the new folders (`sed` on the folder names), then run.
- Check: the Yak dash shows a tricolour, a blank radio, a plain blue-green tablet, no clock logo; the Kraz frame plate and the Magirus cab plate are blank.

## 2. Cab glass: clear, about 95 % transmittance
**Ready-made (2026-10-27, read from the live editor): the truck materials are instances (MaterialInstanceConstant) of the engine's `FBXLegacyPhongSurfaceMaterial` with a Translucent blend override, so nothing is rebuilt, only parameters change.** Found: `M_Kraz_Glass` has Opacity 0.5 and its DiffuseColorMap is `T_Kraz_Seals_BaseColor` (the wrong texture, dark rubber: the grey veil); the Magirus and CT680 glass are the same recipe. Nanite is off on all seven Body meshes (checked), so translucency draws.

`bash scratch/cab_materials.sh apply` (editor lock `acquire vehicles 900` first) sets, per glass instance: Opacity 0.04 (`M_Magirus_InteriorGlass` 0.02, `M_CT680_GaugeGlass` 0.03), DiffuseColorMapWeight / OpacityMapWeight / NormalMapWeight / EmissiveColorMapWeight 0, DiffuseColor (0.9, 0.93, 0.93), SpecularColor 0.12, Shininess 128, BlendMode override Translucent, TwoSided override off; per dashboard instance (5 Kraz, Magirus): EmissiveColorMap = its dashboard texture, EmissiveColorMapWeight 0.3 (section 3); then saves the 15 assets. `dry` prints the 95 calls and changes nothing, `read` prints the current values, `verify` reads the values back and exits 1 on a difference (run after apply and after a restart of the editor). The table below is the target; the script is the exact recipe.

Cause (Unity materials of the three trucks): `M_Kraz_Glass`, `M_Magirus_Glass`, `M_Magirus_InteriorGlass`, `M_CT680_Glass` are tinted by a flat grey atlas texture (mean 0.42 to 0.45, panes 0.47, frames 0.3, a near-black rectangle in the corner: the "band at the top") at a constant alpha of 0.45. That is a 45 % grey veil, plus the dark strip. The CT680 texture has an alpha of 0.56 on average, the same problem.

Fix: replace the content of each of these materials (same asset, so every mesh keeps its slot): Kraz250, Kraz250Dump, Kraz250Tanker, Kraz250Cement, Kraz250Mixer (`M_Kraz_Glass`), Magirus290 (`M_Magirus_Glass`, `M_Magirus_InteriorGlass`), CT680 (`M_CT680_Glass`). `M_CT680_GaugeGlass` gets the same recipe with a constant Opacity 0.03 (HUD session: gauge glass clear too). Leave `*_MirrorGlass` alone. A light tint on the top band of the windscreen is allowed (HUD session) but not needed. Test in the cab view at noon and in shade (journey args or cockpit_args.json); the cab camera is FOV 70, eye 0.93 m behind the wheel: look at the A-pillars and the dash from there.

| Setting | Value |
|---|---|
| Blend Mode / Shading Model | Translucent / Default Lit |
| Two Sided | OFF (HUD session: no double-sided blending in the cab view; the panes face outward) |
| Lighting Mode | Surface Forward Shading |
| Base Color | constant (0.90, 0.93, 0.93), NO texture |
| Metallic / Specular / Roughness | 0 / 0.5 / 0.04 |
| Opacity | Lerp(A = 0.04, B = 0.20, Alpha = Fresnel(Exponent 5, BaseReflectFraction 0.04)) : about 95 % transmittance looking straight through, a faint reflection only at a grazing angle |
| Opacity of `M_Magirus_InteriorGlass` | constant 0.02 (it sits behind the outer pane: two layers would add up) |
| Refraction, Translucency pass, sort priority | none, Standard, 0 |

- The Body static meshes must not be Nanite (Nanite does not draw translucent sections): check `Nanite Settings` of the Body of each truck; the importer already turns it off for meshes with a `_Glass_` slot, these truck meshes came from another import path, so look once.
- Dirt only at the edges: left out (the grey atlas has no real dirt, only frames); add a second texture lookup later if the producer wants it.
- The near-black rectangle of the Kraz atlas (a sun strip) is gone with the texture. If a sun visor is wanted, make it a separate mesh.

## 3. Dial faces readable in shade (HUD session's note)
Done by the same script (no graph change): the Phong parent already has `EmissiveColorMap` + `EmissiveColorMapWeight`; the script points the map at the dashboard texture and sets the weight 0.3, so the bright numerals and the lamp icons glow, the black dash does not. A pawn that wants night / day control creates a dynamic instance of the dashboard slot and sets the scalar `EmissiveColorMapWeight` (0 to 1; 0.3 default; 0.2 noon, 0.6 night is a good start). Optional: the static 0.3 needs no code. The graph recipe below is the fallback if the weight route looks wrong.

The numerals are already near white in `T_<Truck>_Dashboard_BaseColor` (Kraz: speedometer, tachometer, air, fuel...), so the fault is light, not texture. In `M_Kraz_Dashboard` (5 folders), `M_Magirus_Dashboard`: Emissive Color = BaseColor x Saturate((Luminance(BaseColor) - 0.35) x 4) x ScalarParameter `DialGlow` (default 0.6). Only the bright numerals and ticks glow, the black dial and the dash stay as they are. `M_CT680_Dashboard` already has a `T_CT680_Dashboard_Emission` texture (Unity emission 0.3): connect it to Emissive Color x 0.3. The HUD session added the faint cab light (`hts.CabLight`).

## 4. Steering wheel size (measured in the FBX, Blender, metres)
| Truck | Rim diameter | Rim depth | Real heavy truck |
|---|---|---|---|
| Kraz250 (Yak) | 0.457 | 0.035 | 0.45 to 0.52 |
| Magirus290 (Markhor) | 0.579 | 0.158 (dished) | 0.50 to 0.60 (1950s to 60s truck) |
| CT680 (Monal) | 0.448 | 0.056 | 0.45 to 0.52 |
The meshes are not oversized: the Yak rim is 46 cm, slightly smaller than a modern 50 to 52 cm wheel. If it looks huge, the eye is too close to it (distance rim to eye) or the lens is too wide (a 100 degree field of view makes near things large): ask the HUD session to check the camera eye `camera_eye` and the field of view first. If the producer wants 50 cm anyway: scale `Steering_Wheel` 1.09 about its hub (the pawn rotates about the mesh bounds centre, so a uniform scale of the component keeps the axis); not done unasked.

## 5. A modern first truck
- Best fit with what exists: **Truck_Lorry_Box_A / Truck_Lorry_Open_A** (own models): forward-control red cab, 3-axle 6-wheel (twin rear tyres), 9.0 m, Indian-class heavy rigid truck, 100k triangles, no maker marks, own textures. Its cab has no interior yet (empty cab, no wheel, dash, seat, mirrors, gauges). It needs the cockpit kit: `Steering_Wheel` (0.48 m), `Mirror_L/R`, `Gauge_*`, dash, seat, driver on the RIGHT (Indian traffic is left-hand traffic, so build it right-hand drive from the start; the old three are LHD). I can build that in Blender (same part names and the `cab_gauges.json` rows) as the next step.
- `Truck_Goods_B`: cab-over tractor with container body (38k, 6 wheels, 4.2 m wide with mirror arms): from the earlier Unity rigs (no cockpit parts, not drivable yet).
- `Truck_Medium_A` (6.9 m, 3 axles, 80k): older style.
- The Yak flatbed (KrAZ-250 look, cab-over, tarp) is fine as the old second truck, not "modern".
