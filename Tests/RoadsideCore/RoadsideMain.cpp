// Driver of the roadside stage without Unreal: the tests (--tests) or a run on real files (--graph ...). Built by Tests/RoadsideCore/run_roadside.bat.
#include <cstdio>
#include <cstring>
#include <string>

int RunRoadsideTests(const std::string& Root, const std::string& Only);
int RunRoadsideFiles(int Argc, char** Argv);

int main(int Argc, char** Argv)
{
	std::string Root = ".", Only;
	bool bTests = false;
	for (int i = 1; i < Argc; ++i)
	{
		if (!std::strcmp(Argv[i], "--tests")) bTests = true;
		else if (!std::strcmp(Argv[i], "--root") && i + 1 < Argc) Root = Argv[++i];
		else if (!std::strcmp(Argv[i], "--only") && i + 1 < Argc) Only = Argv[++i];
	}
	if (bTests) return RunRoadsideTests(Root, Only);
	return RunRoadsideFiles(Argc, Argv);
}
