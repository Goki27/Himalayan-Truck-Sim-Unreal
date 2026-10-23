using UnrealBuildTool;

public class HtsTrafficCore : ModuleRules
{
	public HtsTrafficCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false;
		bEnableExceptions = true;
		bUseRTTI = false;
		CppStandard = CppStandardVersion.Cpp20;

		// The core is plain C++ (standard library only): the same sources build as a standalone test executable.
		PublicDependencyModuleNames.AddRange(new string[] { "Core" });
	}
}
