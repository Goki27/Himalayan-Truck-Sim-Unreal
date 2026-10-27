#!/bin/bash
# Test of ship_audit.sh: a clean fake package passes; every forbidden thing, planted alone, fails with the right check; odd calls are refused.
#   usage: bash Tools/ship/ship_audit_selftest.sh        (exit 0 = all cases right; works under D:\HimalayanTruckSim_UE\scratch only)
HERE="$(cd "$(dirname "$0")" && pwd)"
AUDIT="$HERE/ship_audit.sh"
BASE="$(cd "$HERE/../../.." && pwd)/scratch/ship_selftest"
rm -rf "$BASE"
mkdir -p "$BASE" || exit 2
Pass=0
Fail=0

Wide() { local s="$1" i; for ((i = 0; i < ${#s}; i++)); do printf '%s\0' "${s:i:1}"; done; }      # UTF-16LE of an ASCII text

NewPkg() {       # a clean package in $BASE/pkg
	rm -rf "$BASE/pkg"
	mkdir -p "$BASE/pkg/Game/Binaries/Win64" "$BASE/pkg/Game/Content/Paks" "$BASE/pkg/Game/Config" "$BASE/pkg/Game/Data/Vehicles"
	{ printf 'MZ\001\002 engine text, Hts truck sim, the catalogue of trucks '; Wide 'HimalayanTruckSim wide text'; printf ' /Game/HimalayanTruckSim/Vehicles/HeavyYakDump/Body.uasset\n'; } > "$BASE/pkg/Game/Binaries/Win64/Game-Win64-Shipping.exe"
	{ printf '../../../HimalayanTruckSim/Content/HimalayanTruckSim/Vehicles/HeavyYakDump/Body.uasset\0'; } > "$BASE/pkg/Game/Content/Paks/Game-Windows.pak"
	printf '{"id": "heavy_yak_dump", "name": "Yak"}\n' > "$BASE/pkg/Game/Data/Vehicles/yak.json"
	printf '[Core]\nx=1\n' > "$BASE/pkg/Game/Config/DefaultGame.ini"
	printf '{"Modules": {"HimalayanTruckSim": "HimalayanTruckSim-Win64-Shipping.dll"}}\n' > "$BASE/pkg/Game/Binaries/Win64/Game.modules"
	printf '{"Plugins": [{"Name": "ModelContextProtocol", "Enabled": true, "TargetAllowList": ["Editor"]}]}\n' > "$BASE/pkg/Game/HimalayanTruckSim.uproject"      # the staged project file names editor plugins
}

# Case <name> <expected exit> <expected text in the output or ""> : the audit runs on $BASE/pkg
Case() {
	local Name="$1" Want="$2" Text="$3" Out Code
	Out="$(bash "$AUDIT" "$BASE/pkg" "${WORDS:-}" 2>&1)"
	Code=$?
	if [ "$Code" = "$Want" ] && { [ -z "$Text" ] || printf "%s" "$Out" | grep -q -i -F -- "$Text"; }; then Pass=$((Pass + 1)); echo "  ok   $Name"
	else Fail=$((Fail + 1)); echo "  FAIL $Name: exit $Code (wanted $Want), wanted text '$Text'"; printf '%s\n' "$Out" | head -5 | sed 's/^/         /'; fi
}

# the word list of the real project, with one pending text for the pending case
WORDS="$BASE/words.txt"
{ cat "$HERE/../../Tests/VehicleCore/data/brand_words.txt"; echo 'pending: /Vehicles/OldKrazFolder  # until the editor renames it'; } > "$WORDS"

NewPkg;                                                                                   Case "a clean package passes" 0 "0 finding"
# names
NewPkg; : > "$BASE/pkg/Game/ue_drive_args.json";                                          Case "ue_drive_args file" 1 "[NAME]"
NewPkg; mkdir -p "$BASE/pkg/Game/Data/Generated"; : > "$BASE/pkg/Game/Data/Generated/Traffic_Test_Args.JSON"; Case "traffic_test_args file (upper case)" 1 "[NAME]"
NewPkg; : > "$BASE/pkg/Game/Binaries/Win64/Game-Win64-Shipping.pdb";                      Case "a pdb" 1 "debug symbols"
NewPkg; : > "$BASE/pkg/Game/Binaries/Win64/HtsDevGame.exe";                               Case "HtsDev file" 1 "private dev copy"
NewPkg; mkdir -p "$BASE/pkg/Game/Content/Maps"; : > "$BASE/pkg/Game/Content/Maps/L_TestRoad.umap"; Case "a test map" 1 "a test map"
NewPkg; : > "$BASE/pkg/Game/Binaries/Win64/UnrealEditor-HtsTrafficEditor.dll";            Case "an editor module" 1 "an editor module"
NewPkg; mkdir -p "$BASE/pkg/Game/Plugins/ModelContextProtocol"; : > "$BASE/pkg/Game/Plugins/ModelContextProtocol/x.dll"; Case "the MCP plugin" 1 "editor-only plugin"
NewPkg; mkdir -p "$BASE/pkg/Game/claude_temp/out"; : > "$BASE/pkg/Game/claude_temp/out/a.txt"; Case "claude_temp folder" 1 "scratch folder"
NewPkg; mkdir -p "$BASE/pkg/Game/claude_temp";                                            Case "an empty claude_temp folder" 1 "scratch folder, empty"
NewPkg; mkdir -p "$BASE/pkg/Game/a b"; : > "$BASE/pkg/Game/a b/ue_drive_args.json";       Case "a name with a space" 1 "a b/ue_drive_args.json"
# modules file
NewPkg; printf '{"Modules": {"HtsTrafficEditor": "x.dll"}}' > "$BASE/pkg/Game/Binaries/Win64/Game.modules"; Case "a module list with an editor module" 1 "[MODULES]"
# strings in the binary
NewPkg; printf 'D:\\HimalayanTruckSim_UE\\HimalayanTruckSim\\Source\\Vehicle\\x.cpp\0' >> "$BASE/pkg/Game/Binaries/Win64/Game-Win64-Shipping.exe"; Case "a narrow studio path in the exe" 1 "himalayantrucksim_ue"
NewPkg; Wide 'D:\HimalayanTruckSim_UE\scratch' >> "$BASE/pkg/Game/Binaries/Win64/Game-Win64-Shipping.exe"; Case "a UTF-16 studio path in the exe" 1 "himalayantrucksim_ue"
NewPkg; Wide 'Data/Generated/ue_drive_args.json' >> "$BASE/pkg/Game/Binaries/Win64/Game-Win64-Shipping.exe"; Case "a UTF-16 ue_drive_args in the exe" 1 "ue_drive_args"
NewPkg; Wide '-HtsDirectDrive' >> "$BASE/pkg/Game/Binaries/Win64/Game-Win64-Shipping.exe"; Case "a UTF-16 -HtsDirectDrive in the exe" 1 "htsdirectdrive"
NewPkg; printf 'C:\\Users\\GS119577\\x' >> "$BASE/pkg/Game/Binaries/Win64/Game-Win64-Shipping.exe"; Case "the studio account in the exe" 1 "gs119577"
NewPkg; printf 'see claude_temp/out/log.txt\n' >> "$BASE/pkg/Game/Config/DefaultGame.ini"; Case "claude_temp in an ini" 1 "claude_temp"
NewPkg; Wide 'ModelContextProtocol' >> "$BASE/pkg/Game/Binaries/Win64/Game-Win64-Shipping.exe"; Case "the MCP name in the exe" 1 "modelcontextprotocol"
# brand words
NewPkg; : > "$BASE/pkg/Game/Data/Vehicles/heavy_kraz250.json";                            Case "a brand word in a file name" 1 "[BRAND]"
NewPkg; printf '{"id": "Kraz250Dump"}\n' > "$BASE/pkg/Game/Data/Vehicles/yak.json";       Case "a camel-case brand word in a text file" 1 "kraz"
NewPkg; printf '{"id": "KrAZ"}\n' > "$BASE/pkg/Game/Data/Vehicles/yak.json";              Case "a brand word in capitals" 1 "kraz"
NewPkg; printf '../../../HimalayanTruckSim/Content/HimalayanTruckSim/Vehicles/Magirus999/Body.uasset\0' >> "$BASE/pkg/Game/Content/Paks/Game-Windows.pak"; Case "a brand word in a pak index" 1 "magirus"
NewPkg; printf '/Game/HimalayanTruckSim/Vehicles/Kamaz/Body.uasset' >> "$BASE/pkg/Game/Binaries/Win64/Game-Win64-Shipping.exe"; Case "a brand word in an asset path of the exe" 1 "kamaz"
NewPkg; printf '{"x": "the catalogue of a scattered load, a data_table"}\n' > "$BASE/pkg/Game/Data/Vehicles/yak.json"; Case "ordinary words that hold a short brand word are fine" 0 "0 finding"
NewPkg; printf '{"path": "/Game/HimalayanTruckSim/Vehicles/OldKrazFolder/Body"}\n' > "$BASE/pkg/Game/Data/Vehicles/yak.json"; Case "a pending text is allowed" 0 "0 finding"
NewPkg; printf '{"path": "/Game/HimalayanTruckSim/Vehicles/OldKrazFolder/Body", "id": "kraz"}\n' > "$BASE/pkg/Game/Data/Vehicles/yak.json"; Case "a pending text does not hide a real hit on the same line" 1 "kraz"
# calls
Out="$(bash "$AUDIT" 2>&1)"; Code=$?;                                                     [ "$Code" = 2 ] && { Pass=$((Pass + 1)); echo "  ok   no folder is refused"; } || { Fail=$((Fail + 1)); echo "  FAIL no folder: exit $Code"; }
Out="$(bash "$AUDIT" "$BASE/does_not_exist" 2>&1)"; Code=$?;                              [ "$Code" = 2 ] && { Pass=$((Pass + 1)); echo "  ok   a missing folder is refused"; } || { Fail=$((Fail + 1)); echo "  FAIL missing folder: exit $Code"; }
mkdir -p "$BASE/empty"; Out="$(bash "$AUDIT" "$BASE/empty" "$WORDS" 2>&1)"; Code=$?;      [ "$Code" = 2 ] && { Pass=$((Pass + 1)); echo "  ok   an empty folder is refused"; } || { Fail=$((Fail + 1)); echo "  FAIL empty folder: exit $Code"; }
NewPkg; Out="$(bash "$AUDIT" "$BASE/pkg" "$BASE/nowords.txt" 2>&1)"; Code=$?;             [ "$Code" = 2 ] && { Pass=$((Pass + 1)); echo "  ok   a missing word list is refused"; } || { Fail=$((Fail + 1)); echo "  FAIL missing word list: exit $Code"; }

rm -rf "$BASE"
echo "ship_audit_selftest: $Pass passed, $Fail failed"
[ "$Fail" -eq 0 ]
