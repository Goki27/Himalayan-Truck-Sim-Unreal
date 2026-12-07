# Project card

Himalayan Truck Sim (Cargo Craft Games): realistic PC truck career game, Unreal Engine 5.8 (stay on 5.8), C++.

## Where
- Project and git repo: `D:\HimalayanTruckSim_UE\HimalayanTruckSim\HimalayanTruckSim.uproject`. Engine: `D:\UE\UE_5.8`.
- Default map: the 1:1 Almora - Ranikhet corridor. The 1:19 Kumaon map is the old one.
- Temp scripts, logs, shots: `D:\HimalayanTruckSim_UE\claude_temp\` (not C:). Old run scripts: `D:\HimalayanTruckSim_UE\scratch\`.
- `HimalayanTruckSim 5.9` folder: test copy; holds `AssetDrop` (generated assets). Old Unity game `D:\HimalayanTruckSim\`: reference only, never delete.
- Docs index: `README.md` in Docs. State and open items: `HANDOVER_NEXT_SESSION.md` (top), `TIMELINE.md`.

## Build (editor closed)
```
UE_SKIP_UBT_SDK_SETUP=1 cmd //c 'D:\UE\UE_5.8\Engine\Build\BatchFiles\Build.bat HimalayanTruckSimEditor Win64 Development -Project=D:\HimalayanTruckSim_UE\HimalayanTruckSim\HimalayanTruckSim.uproject -WaitMutex'
```

## Tests without the editor
Run the suite of what you changed: `Tests/WorldCore/run_tests.bat`, `Tests/VehicleCore/run_tests.bat`, `Tests/UiCore/run_tests.bat`, `Tests/InputCore/run_tests.bat`, `Tests/TollCore/run_tests.bat`, `Plugins/HtsTraffic/Tests/run_tests.bat`.

## Game and editor runs
- Always muted: `-nosound`. Helper: `claude_temp/fixtures/run_args.sh` (name, args json).
- Never use CaptureEditorImage (it captures the producer's screen); viewport or game renders only.
- Editor MCP client without tools loaded: `Tools/uemcp.py`.
