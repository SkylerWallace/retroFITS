// Dev probe of the 1.2 layout facts (rui_probe.cpp): built only with RUI_DEV_PROBE.
#pragma once
#include <stdint.h>

namespace rui {

#ifdef RUI_DEV_PROBE
// `arranged`: the left column is rearranged now (LeftState::applied). The left column is logged at the first window
// and again once its drawn geometry has settled after each change of `arranged`.
void ProbeScreen(void* window, int32_t member, bool arranged);
#endif

}  // namespace rui
