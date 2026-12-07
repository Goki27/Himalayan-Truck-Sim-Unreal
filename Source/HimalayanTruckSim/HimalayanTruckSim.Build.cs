// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class HimalayanTruckSim : ModuleRules
{
	public HimalayanTruckSim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);   // includes are written from the module root: "Vehicle/HtsVehicleSim.h"
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "PhysicsCore", "Chaos", "ProceduralMeshComponent", "Json", "HtsTraffic", "HtsTrafficCore", "Niagara", "NiagaraCore" });   // Niagara, NiagaraCore: the exhaust smoke (Vehicle/HtsExhaustSmoke); HtsTrafficCore: the pawn calls the lamp rules (HtsLamps.h) itself, and an editor DLL links only the import libraries of its own dependencies

		PrivateDependencyModuleNames.AddRange(new string[] { "ChaosSolverEngine", "UMG", "Slate", "SlateCore", "EngineSettings", "RenderCore", "AudioMixer", "CommonUI", "CommonInput", "ApplicationCore", "Landscape" });   // UMG, Slate, SlateCore: the world map screen (UI/); AudioMixer: the vehicle synthesiser voice (USynthComponent)
		if (Target.Platform == UnrealTargetPlatform.Win64) PublicSystemLibraries.AddRange(new string[] { "dinput8.lib", "dxguid.lib" });   // Input/HtsDirectInput: wheels, pedals, shifters and force feedback through Windows DirectInput 8

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
