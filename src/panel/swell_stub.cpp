// Compile SWELL function pointer table for this extension.
//
// SWELL_PROVIDED_BY_APP tells swell-modstub-generic.cpp to declare all SWELL
// function pointer globals and provide SWELL_dllMain to populate them from the
// host application (REAPER) via GetFunc at runtime.  No GTK headers needed.
//
// This file must be compiled exactly once per extension binary.
// macOS uses WDL's swell-modstub.mm instead (see CMakeLists.txt).
#if !defined(_WIN32) && !defined(__APPLE__)

// SWELL_PROVIDED_BY_APP comes from CMakeLists.txt, not a #define here.
#include "WDL/swell/swell-modstub-generic.cpp"
#endif
