# Artist guide (Unreal project)

How to work in this project without breaking anyone else's work, and without the map pipeline overwriting yours.

## Folders
| Folder | What | Who edits |
|---|---|---|
| `/Game/HimalayanTruckSim/` | everything we make: `Maps`, `Roads`, `Materials`, `Meshes`, `Textures`, `Data`, `FX`, `UI`, `Audio`, `Blueprints` | the team |
| `/Game/<PackName>/` (Iceland_Environment, StylizedBridge, TileableForestRoad, CitySampleVehicles, ...) | Fab packs exactly as Fab installed them | nobody: never edit, move or rename. Make a material instance or a copy under `/Game/HimalayanTruckSim/` instead |
| `Data/Raw`, `Data/Generated` (on disk, not in Content) | map pipeline input and output | the pipeline only |

## Names (Unreal standard prefixes)
`SM_` static mesh, `SK_` skeletal mesh, `M_` material, `MI_` material instance, `MF_` material function, `T_` texture
(suffix `_D` / `_N` / `_ORM`), `BP_` blueprint, `DA_` data asset, `NS_` Niagara system, `WBP_` widget, `L_` sub-level,
`PCG_` PCG graph. Player-visible names are fictional (Yak 6x4, Monal 6x4 ...); never real truck brands in anything public.

## The Kumaon map
- One World Partition map: `/Game/HimalayanTruckSim/Maps/Kumaon`. Each actor is saved in its own file, so two people
  can work in different places at the same time. Load only the area you work on (World Partition window: select cells,
  Load Region From Selection).
- **Terrain:** the landscape has two edit layers. `Layer` is the pipeline's (real elevation + road carving) and is
  replaced on every rebuild. **Sculpt only on `Artist_Sculpt`**: it sits on top and is never touched by a rebuild.
- **Roads:** every road is an `HtsRoad` actor (Outliner folders Roads/NH, Roads/SH, Roads/ODR; label = road number).
  Select one and edit `Points`, `WidthM`, `ShoulderM` or the materials in the Details panel; the mesh rebuilds. The
  real length (`RealLengthM`) is what the game shows and pays; leave it. Tell the tools owner when you edit a road's
  points, so the next pipeline run keeps your version (until roads move into the editor fully, the JSON is the source).
- **Never place anything solid in a driving lane** (rule R8): rocks, props and rubble go on the verges only.

## Code and data
- Tuning numbers live in data assets (`DA_...`, `UHtsVehicleSpec`), not in code: change values there.
- Internal / debug tools never ship: they live in editor-only modules or are compiled out of release builds.
- Commits: one topic per commit, message says what and why. Large binaries go through Git LFS automatically.

## Before you hand anything over
Look at it in the game view (not just the viewport), next to the reference (ETS2 / SnowRunner / The Bus), at day and
dusk. Check every copy of what you changed, not only the one you were asked about.
