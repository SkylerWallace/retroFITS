// Dev probe of the 1.2 layout facts (rui_probe.cpp): built only with RUI_DEV_PROBE.
#pragma once
#include <stdint.h>

namespace rui {

#ifdef RUI_DEV_PROBE
void ProbeScreen(void* window, int32_t member);
#endif

}  // namespace rui
