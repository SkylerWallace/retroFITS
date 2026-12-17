// Exercise the actual pre-mount adapter without a copy of the game.
#include "third_party/reFramework/Archives.h"
#include <cassert>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>

namespace mesh_compatibility { enum class Target { Rebirth104, Rebirth105 }; }
using Target = mesh_compatibility::Target;
static bool legacyRuntime;
static int prepared104, prepared105, loose, acceptedCount;
struct NativePakPath { const wchar_t* data; int length, capacity; };
struct PendingArchive {
    struct Trace {
        std::wstring source;
        void Record(const char*) {}
    } trace;
    std::wstring replacement;
    std::function<void()> accepted;
};

template<Target target>
int PreparePluginArchive(const NativePakPath* name, PendingArchive& pending) {
    assert(name->length == int(wcslen(name->data)) + 1);
    if constexpr (target == Target::Rebirth104) ++prepared104;
    else ++prepared105;
    pending.accepted = [] { ++acceptedCount; };
    return RF_OBSERVE;
}
int PrepareLooseArchive(const RF_Request&, PendingArchive&) {
    ++loose;
    return RF_OBSERVE;
}
#include "FrameworkArchives.inl"

int main() {
    static_assert(!CanRegisterPack(true, false, false));
    static_assert(CanRegisterPack(true, false, true));
    static_assert(CanRegisterPack(true, true, false));
    static_assert(CanRegisterPack(false, false, false));
    RF_Request request{sizeof(RF_Request), RF_PLUGIN_ARCHIVE, 0, 1, L"pack.pak", nullptr, 0};
    auto dispatch = [&](unsigned origin, int outcome) {
        RF_Choice choice{};
        request.origin = origin;
        const auto action = PrepareForFramework(nullptr, &request, &choice);
        if (action == RF_PASS) assert(!choice.ticket);
        else FinishFrameworkMount(nullptr, &request, choice.ticket, outcome, nullptr);
        return action;
    };
    legacyRuntime = true;
    assert(dispatch(RF_PLUGIN_ARCHIVE, RF_REJECTED) == RF_OBSERVE && !acceptedCount);
    assert(dispatch(RF_PLUGIN_ARCHIVE, RF_MOUNTED) == RF_OBSERVE && acceptedCount == 1);
    assert(dispatch(RF_LOOSE_ARCHIVE, RF_MOUNTED) == RF_PASS);
    assert(dispatch(RF_MANAGED_ARCHIVE, RF_MOUNTED) == RF_PASS);
    assert(prepared104 == 2 && !prepared105 && !loose);
    legacyRuntime = false;
    assert(dispatch(RF_PLUGIN_ARCHIVE, RF_MOUNTED) == RF_OBSERVE && acceptedCount == 2);
    assert(dispatch(RF_LOOSE_ARCHIVE, RF_MOUNTED) == RF_OBSERVE);
    assert(dispatch(RF_MANAGED_ARCHIVE, RF_MOUNTED) == RF_OBSERVE);
    assert(prepared104 == 2 && prepared105 == 1 && loose == 2);
    puts("Managed archive routing and mount acceptance passed on both layouts");
}
