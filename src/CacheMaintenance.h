#pragma once

#include "OutfitCache.h"

namespace outfit_cache {

// A successful preparation, including a native pack that replaces a conversion.
// Cleanup only runs at registration, never from DllMain or a directory scan.
using Target = mesh_compatibility::Target;
void Observe(const Path& source, const Path& prepared, Target target, bool published = false,
             const wchar_t* companion = L"") noexcept;
void Maintain(const Path& root, Target target, Logger log) noexcept;

// The legacy result has already passed validation and catalog inspection.
// Failure leaves its current path usable and is never a reason to skip a pack.
bool Migrate(const StockRecipe& stock, const Path& finalToc, const Path& destination,
             const startup::FreshHash& fresh, Trace& trace);

} // namespace outfit_cache
