// Copy-local declarations shared by the library's own files. Nothing here crosses between copies: only the structs in
// rui_registry.h do.
#pragma once
#include "rui_registry.h"

namespace rui {

// This copy's implementation table (rui_impl.cpp).
extern const Impl kImpl;

// The registry this copy joined, or null (rui_connect.cpp).
Registry* CurrentRegistry();

// Whether this copy can serve the running game; fills why when not (rui_build.cpp, or the test override).
bool CheckEligible(char* why, size_t why_size);

// Installs this copy's forwarders (rui_hooks.cpp). Under RUI_TESTING it installs fake sites instead of touching any
// game code.
bool InstallHookLayer(Registry* r);

// The registry's lock, for every change to rows and clients (rui_connect.cpp).
void LockRegistry(Registry* r);
void UnlockRegistry(Registry* r);

// Bounded copies that always terminate.
void CopyText(char* dst, size_t dst_count, const char* src);
void CopyWide(wchar_t* dst, size_t dst_count, const wchar_t* src);

// One line in RebirthUI.log beside the game exe (or the test exe), with the copy's version.
void Log(const char* fmt, ...);

#ifdef RUI_TESTING
// Test-only controls (rui_testing.cpp).
extern int g_test_eligible;            // -1 = real check, 0 = not eligible, 1 = eligible
extern char g_test_why[128];
extern long g_test_exec_hits;          // on_exec calls that reached this copy's implementation
extern long g_test_adopts;
extern int g_test_install_ok;           // 0: the test hook layer refuses to install
#endif

}  // namespace rui
