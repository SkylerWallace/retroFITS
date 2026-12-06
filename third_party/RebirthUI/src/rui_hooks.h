#pragma once
#include "rui_registry.h"

namespace rui {

void* ExecForwarderFor(int slot);
void* KeyDownForwarderAddress();
void* RefreshForwarderAddress();
void* TickForwarderAddress();
void SetHookRegistry(Registry* r);

// Installs the forwarders into the running game (rui_game_install.cpp): all or nothing.
bool InstallGameHooks(Registry* r);

#ifdef RUI_TESTING
long TestOriginalCalls();
#endif

}  // namespace rui
