// The address map's rebirth_addr (MIT; third_party/rebirth_addr, unchanged) under namespace rui_addr: a mod that links
// its own copy of rebirth_addr keeps its own symbols and state. Include this, never the third-party header directly.
#pragma once
#ifndef REBIRTH_ADDR_NAMESPACE
#define REBIRTH_ADDR_NAMESPACE rui_addr
#endif
#include "../third_party/rebirth_addr/rebirth_addr.h"
