#include "Modules/ModuleManager.h"

// HtsTrafficCore is a plain-C++ library (no engine types); this is only the module-registration stub UBT needs to link it.
// Lives in its own subfolder (not directly under Private/) so Tests/run_tests.bat's shallow "Private/*.cpp" wildcard skips
// it: the standalone build has no Engine headers, and this file needs Modules/ModuleManager.h. UBT itself scans the whole
// module tree recursively, so it still finds and compiles this file from here.
IMPLEMENT_MODULE(FDefaultModuleImpl, HtsTrafficCore)
