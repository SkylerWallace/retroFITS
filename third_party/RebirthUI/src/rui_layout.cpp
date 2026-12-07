// See rui_layout.h. Reads only the game's reflection (and the live objects it describes); writes nothing in the game.
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <new>
#include "rui_layout.h"
#include "rui_build.h"
#include "rui_sites.h"
#include "rui_internal.h"
#include "rui_names.h"
#ifdef RUI_DEV_PROBE
#include "rui_addr.h"
#endif

namespace rui {

const LayoutEntry kLayoutEntries[int(LayoutId::Count)] = {
#define RUI_LAYOUT(id, cls, path, add, expect) {#id, cls, path, add, expect},
#include "rui_layout_table.inc"
#undef RUI_LAYOUT
};
uint32_t g_layout[int(LayoutId::Count) ? int(LayoutId::Count) : 1];

namespace {

// Engine layout (rui_layout.h).
constexpr uint32_t kObjClass = 0x10, kObjName = 0x18;
constexpr uint32_t kStructSuper = 0x40, kStructChildProps = 0x50, kStructSize = 0x58;
constexpr uint32_t kFieldClass = 0x08, kFieldNext = 0x20, kFieldName = 0x28;
constexpr uint32_t kPropArrayDim = 0x38, kPropElementSize = 0x3C, kPropOffset = 0x4C;
constexpr uint32_t kPropType = 0x78;       // PropertyClass, Struct or Inner
constexpr uint32_t kClassPropMeta = 0x80;  // FClassProperty::MetaClass
constexpr uint32_t kBoolByteOffset = 0x79;

constexpr int kMaxStructs = 1024;
constexpr int kMaxObjects = 4096;
constexpr int kMaxDepth = 8;
constexpr int kMaxFields = 4096;      // per struct: a longer chain is a bad read
constexpr int kMaxArray = 256;        // object pointers read from one TArray
constexpr int kMaxSupers = 64;

// Guarded reads: a bad pointer gives false, not an access violation.
bool Read(const void* p, uint32_t offset, void* out, size_t size)
{
    if (!p) return false;
    __try {
        memcpy(out, static_cast<const uint8_t*>(p) + offset, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
const void* Ptr(const void* p, uint32_t offset)
{
    const void* v = nullptr;
    return Read(p, offset, &v, sizeof v) ? v : nullptr;
}
template <class T>
T Val(const void* p, uint32_t offset, T fallback = T())
{
    T v;
    return Read(p, offset, &v, sizeof v) ? v : fallback;
}

// Object: a strong object pointer (followed in live objects); Ref: a weak, lazy or soft one (only its declared type).
enum class Kind : uint8_t { Other, Object, Ref, Class, Struct, Array, Bool };

Kind KindOf(const char* name)
{
    if (!strcmp(name, "ObjectProperty")) return Kind::Object;
    if (!strcmp(name, "WeakObjectProperty") || !strcmp(name, "LazyObjectProperty") || !strcmp(name, "SoftObjectProperty"))
        return Kind::Ref;
    if (!strcmp(name, "ClassProperty") || !strcmp(name, "SoftClassProperty")) return Kind::Class;
    if (!strcmp(name, "StructProperty")) return Kind::Struct;
    if (!strcmp(name, "ArrayProperty")) return Kind::Array;
    if (!strcmp(name, "BoolProperty")) return Kind::Bool;
    return Kind::Other;
}

// A set of pointers (open addressing; never more than half full).
template <int kSlots>
class PointerSet {
public:
    // False when p was already in, or the set is full.
    bool Insert(const void* p)
    {
        if (used_ * 2 >= kSlots) return false;
        uint64_t h = (reinterpret_cast<uint64_t>(p) >> 3) * 0x9E3779B97F4A7C15ull;
        for (uint32_t k = uint32_t(h >> 40) & (kSlots - 1);; k = (k + 1) & (kSlots - 1)) {
            if (slots_[k] == p) return false;
            if (!slots_[k]) { slots_[k] = p; ++used_; return true; }
        }
    }
private:
    const void* slots_[kSlots] = {};
    int used_ = 0;
};

class Walk {
public:
    Walk(LayoutNameText names, const char* const* wanted, int nwanted) : names_(names), wanted_(wanted), nwanted_(nwanted)
    {
        remaining_ = nwanted;
        memset(wanted_found_, 0, sizeof wanted_found_);
    }

    bool Name(const void* fname_at, char* out, size_t size) const
    {
        uint32_t id[2];
        if (!Read(fname_at, 0, id, sizeof id)) return false;
        return names_(id[0], id[1], out, size);
    }

    // A property's kind, by its FFieldClass's name (cached by FFieldClass).
    Kind KindOfField(const void* field)
    {
        const void* fc = Ptr(field, kFieldClass);
        if (!fc) return Kind::Other;
        for (int k = 0; k < nkinds_; ++k)
            if (kind_class_[k] == fc) return kinds_[k];
        char name[64];
        const Kind kind = Name(fc, name, sizeof name) ? KindOf(name) : Kind::Other;
        if (nkinds_ < 64) {
            kind_class_[nkinds_] = fc;
            kinds_[nkinds_++] = kind;
        }
        return kind;
    }

    // A struct (class or script struct), its supers and, for an object's class, its metaclass.
    void AddStruct(const void* s)
    {
        for (int n = 0; s && n < kMaxSupers; ++n, s = Ptr(s, kStructSuper)) {
            if (nstructs_ == kMaxStructs) { full_ = true; return; }
            if (!struct_set_.Insert(s)) return;   // known already (and so are its supers)
            structs_[nstructs_] = s;
            char* name = struct_names_[nstructs_];
            if (!Name(static_cast<const uint8_t*>(s) + kObjName, name, sizeof struct_names_[0])) name[0] = 0;
            ++nstructs_;
            for (int w = 0; w < nwanted_; ++w)
                if (!wanted_found_[w] && !strcmp(wanted_[w], name)) { wanted_found_[w] = true; --remaining_; }
        }
    }

    // The declared types of one struct's own properties.
    void ScanDeclared(const void* s)
    {
        int n = 0;
        for (const void* f = Ptr(s, kStructChildProps); f && n < kMaxFields; f = Ptr(f, kFieldNext), ++n) DeclaredType(f);
    }
    void DeclaredType(const void* f)
    {
        switch (KindOfField(f)) {
        case Kind::Object:
        case Kind::Ref: AddStruct(Ptr(f, kPropType)); break;
        case Kind::Class: AddStruct(Ptr(f, kPropType)); AddStruct(Ptr(f, kClassPropMeta)); break;
        case Kind::Struct: AddStruct(Ptr(f, kPropType)); break;
        case Kind::Array: if (const void* inner = Ptr(f, kPropType)) DeclaredType(inner); break;
        default: break;
        }
    }

    void AddObject(const void* o, int depth)
    {
        if (!o || depth > kMaxDepth) return;
        if (nobjects_ == kMaxObjects) { full_ = true; return; }
        const void* cls = Ptr(o, kObjClass);
        if (!cls || !object_set_.Insert(o)) return;
        objects_[nobjects_] = o;
        depth_[nobjects_++] = uint8_t(depth);
        AddStruct(Ptr(cls, kObjClass));   // the metaclass (UWidgetBlueprintGeneratedClass for a widget blueprint)
        AddStruct(cls);
    }

    // What one live object's object, class and array-of-object properties hold.
    void VisitObject(int index)
    {
        const void* o = objects_[index];
        const int depth = depth_[index];
        int supers = 0;
        for (const void* s = Ptr(o, kObjClass); s && supers < kMaxSupers; s = Ptr(s, kStructSuper), ++supers) {
            int n = 0;
            for (const void* f = Ptr(s, kStructChildProps); f && n < kMaxFields; f = Ptr(f, kFieldNext), ++n) {
                const Kind kind = KindOfField(f);
                if (kind != Kind::Object && kind != Kind::Class && kind != Kind::Array) continue;
                const uint32_t at = Val<uint32_t>(f, kPropOffset, 0xFFFFFFFF);
                if (at == 0xFFFFFFFF) continue;
                if (kind == Kind::Array) {
                    const void* inner = Ptr(f, kPropType);
                    if (!inner || KindOfField(inner) != Kind::Object) continue;
                    const void* data = Ptr(o, at);
                    const int32_t num = Val<int32_t>(o, at + 8, 0);
                    for (int32_t e = 0; data && e < num && e < kMaxArray; ++e) AddObject(Ptr(data, uint32_t(e) * 8), depth + 1);
                    continue;
                }
                const int32_t dim = Val<int32_t>(f, kPropArrayDim, 1);
                for (int32_t e = 0; e < dim && e < 64; ++e) {
                    const void* v = Ptr(o, at + uint32_t(e) * 8);
                    if (kind == Kind::Class) AddStruct(v);
                    else AddObject(v, depth + 1);
                }
            }
        }
    }

    // Breadth first: objects in the order found, and every collected struct's declared types, until nothing is left
    // or every wanted class is known.
    void Run(const void* root)
    {
        AddObject(root, 0);
        int next_object = 0, next_struct = 0;
        while (remaining_ > 0) {
            if (next_struct < nstructs_) { ScanDeclared(structs_[next_struct++]); continue; }
            if (next_object < nobjects_) { VisitObject(next_object++); continue; }
            break;
        }
    }
    // The nth collected struct named name (null when there are fewer).
    const void* Find(const char* name, int nth) const
    {
        for (int k = 0; k < nstructs_; ++k)
            if (!strcmp(struct_names_[k], name) && nth-- == 0) return structs_[k];
        return nullptr;
    }

    // A property by name in s or its supers; owner gets the struct that declares it.
    const void* Property(const void* s, const char* name, size_t name_len, const void** owner) const
    {
        int supers = 0;
        for (; s && supers < kMaxSupers; s = Ptr(s, kStructSuper), ++supers) {
            int n = 0;
            for (const void* f = Ptr(s, kStructChildProps); f && n < kMaxFields; f = Ptr(f, kFieldNext), ++n) {
                char text[128];
                if (!Name(static_cast<const uint8_t*>(f) + kFieldName, text, sizeof text)) continue;
                if (strlen(text) == name_len && !memcmp(text, name, name_len)) {
                    *owner = s;
                    return f;
                }
            }
        }
        return nullptr;
    }

    // One entry against one struct: false with why when a name is missing or an offset falls outside its owner.
    bool Value(const void* s, const char* path, int32_t add, uint32_t* out, char* why, size_t why_size)
    {
        if (!*path) {
            const int32_t size = Val<int32_t>(s, kStructSize, -1);
            if (size <= 0) return Fail(why, why_size, "no PropertiesSize");
            *out = uint32_t(size + add);
            return true;
        }
        uint32_t offset = 0, last_size = 0;
        const char* seg = path;
        const char* colon = strchr(path, ':');
        const char* end = colon ? colon : path + strlen(path);
        while (seg < end) {
            const char* dot = static_cast<const char*>(memchr(seg, '.', size_t(end - seg)));
            const size_t len = size_t((dot ? dot : end) - seg);
            const void* owner = nullptr;
            const void* f = Property(s, seg, len, &owner);
            if (!f) return Fail(why, why_size, "no property %.*s", int(len), seg);
            const int32_t at = Val<int32_t>(f, kPropOffset, -1);
            const int32_t element = Val<int32_t>(f, kPropElementSize, -1);
            const int32_t dim = Val<int32_t>(f, kPropArrayDim, -1);
            const int32_t owner_size = Val<int32_t>(owner, kStructSize, -1);
            if (at < 0 || element <= 0 || dim <= 0 || owner_size <= 0 || int64_t(at) + int64_t(element) * dim > owner_size)
                return Fail(why, why_size, "%.*s at %d (+%d x %d) is outside its owner (%d)", int(len), seg, at, element,
                            dim, owner_size);
            offset += uint32_t(at);
            last_size = uint32_t(element * dim);
            const Kind kind = KindOfField(f);
            if (kind == Kind::Bool) offset += Val<uint8_t>(f, kBoolByteOffset, 0);
            if (!dot) break;
            if (kind != Kind::Struct) return Fail(why, why_size, "%.*s is not a struct", int(len), seg);
            s = Ptr(f, kPropType);
            if (!s) return Fail(why, why_size, "%.*s has no struct", int(len), seg);
            seg = dot + 1;
        }
        if (colon && !strcmp(colon, ":size")) offset = last_size;
        else if (colon && !strcmp(colon, ":end")) offset += last_size;
        else if (colon) return Fail(why, why_size, "unknown suffix %s", colon);
        *out = offset + uint32_t(add);
        return true;
    }

    int structs() const { return nstructs_; }
    int objects() const { return nobjects_; }
    bool full() const { return full_; }

private:
    static bool Fail(char* why, size_t why_size, const char* fmt, ...)
    {
        va_list args;
        va_start(args, fmt);
        vsnprintf(why, why_size, fmt, args);
        va_end(args);
        return false;
    }

    LayoutNameText names_;
    const char* const* wanted_;
    int nwanted_;
    int remaining_ = 0;
    bool wanted_found_[512];
    PointerSet<kMaxStructs * 4> struct_set_;
    PointerSet<kMaxObjects * 4> object_set_;
    const void* structs_[kMaxStructs];
    char struct_names_[kMaxStructs][64];
    int nstructs_ = 0;
    const void* objects_[kMaxObjects];
    uint8_t depth_[kMaxObjects];
    int nobjects_ = 0;
    const void* kind_class_[64];
    Kind kinds_[64];
    int nkinds_ = 0;
    bool full_ = false;
};

void Append(char* out, size_t size, const char* fmt, ...)
{
    const size_t used = strlen(out);
    if (used + 1 >= size) return;
    va_list args;
    va_start(args, fmt);
    vsnprintf(out + used, size - used, fmt, args);
    va_end(args);
}

bool GameNameText(uint32_t index, uint32_t number, char* out, size_t out_size)
{
    const NamePool& pool = GameNamePool();
    return pool.blocks && DecodeName(pool, index, number, out, out_size);
}

bool g_ready = false;
bool g_tried = false;
// A walk that missed something is tried again, at most kLayoutTries times in all: on another equipment window, or on
// the same one kRetryCalls calls later (about two seconds of its ticks: lazily made cells exist by then).
constexpr int kLayoutTries = 6;
constexpr int kRetryCalls = 120;
int g_tries = 0;
int g_calls_since = 0;
const void* g_last_window = nullptr;
LayoutResult g_result;

}  // namespace

bool ResolveLayout(const void* root, const LayoutEntry* entries, int count, uint32_t* out, LayoutNameText names,
                   LayoutResult* result)
{
    *result = LayoutResult();
    // The distinct class names the entries name.
    static const char* wanted[512];
    int nwanted = 0;
    for (int e = 0; e < count; ++e) {
        bool seen = false;
        for (int w = 0; w < nwanted && !seen; ++w) seen = !strcmp(wanted[w], entries[e].cls);
        if (!seen && nwanted < 512) wanted[nwanted++] = entries[e].cls;
    }
    static Walk* walk_storage = nullptr;   // large (about 100 KB): kept off the stack
    if (!walk_storage) walk_storage = static_cast<Walk*>(malloc(sizeof(Walk)));
    if (!walk_storage) {
        snprintf(result->status, sizeof result->status, "layout: out of memory");
        return false;
    }
    Walk& walk = *new (walk_storage) Walk(names, wanted, nwanted);
    walk.Run(root);
    result->classes = walk.structs();
    result->objects = walk.objects();

    char missing[400] = "", differ[400] = "";
    for (int e = 0; e < count; ++e) {
        out[e] = 0;
        const LayoutEntry& entry = entries[e];
        char why[160] = "not reached from the window";
        uint32_t value = 0;
        bool ok = false, ambiguous = false;
        for (int nth = 0;; ++nth) {
            const void* s = walk.Find(entry.cls, nth);
            if (!s) break;
            uint32_t v = 0;
            char w[160];
            if (!walk.Value(s, entry.path, entry.add, &v, w, sizeof w)) {
                if (!ok) memcpy(why, w, sizeof why);
                continue;
            }
            if (ok && v != value) ambiguous = true;
            value = v;
            ok = true;
        }
        if (ambiguous) { ok = false; snprintf(why, sizeof why, "two classes of that name disagree"); }
        if (!ok) {
            ++result->missing;
            Append(missing, sizeof missing, "%s%s.%s (%s)", result->missing > 1 ? ", " : "", entry.cls, entry.path, why);
            continue;
        }
        out[e] = value;
        ++result->found;
        if (value != entry.expect) {
            ++result->differ;
            Append(differ, sizeof differ, "%s%s 0x%x (1.005: 0x%x)", result->differ > 1 ? ", " : "", entry.id, value,
                   entry.expect);
        }
    }
    snprintf(result->status, sizeof result->status, "layout: %d of %d found (%d classes, %d objects%s)", result->found,
             count, result->classes, result->objects, walk.full() ? ", walk limit reached" : "");
    if (!result->differ && !result->missing) Append(result->status, sizeof result->status, ", all equal to 1.005");
    if (result->differ) Append(result->status, sizeof result->status, "; %d differ from 1.005: %s", result->differ, differ);
    if (result->missing) Append(result->status, sizeof result->status, "; missing: %s", missing);
    walk.~Walk();
    return result->missing == 0;
}

#ifdef RUI_TESTING
uint32_t g_test_member = 0, g_test_state = 0;
#endif

uint32_t WindowMemberOffset()
{
#ifdef RUI_TESTING
    if (g_test_member) return g_test_member;
#endif
    const BuildInfo* build = CurrentBuild();
    return build && build->sites ? build->sites->member_offset : 0;
}

uint32_t WindowStateOffset()
{
#ifdef RUI_TESTING
    if (g_test_state) return g_test_state;
#endif
    const BuildInfo* build = CurrentBuild();
    return build && build->sites ? build->sites->state_offset : 0;
}

bool LayoutReady() { return g_ready; }
bool LayoutFailed() { return g_tried && !g_ready; }

bool LayoutResolveFrom(const void* window)
{
    if (g_ready) return true;
    if (g_tried) {
        if (g_tries >= kLayoutTries || !window) return false;
        if (window == g_last_window && ++g_calls_since < kRetryCalls) return false;
    }
    g_tried = true;
    ++g_tries;
    g_calls_since = 0;
    g_last_window = window;
    LARGE_INTEGER t0, t1, f;
    QueryPerformanceCounter(&t0);
    g_ready = ResolveLayout(window, kLayoutEntries, int(LayoutId::Count), g_layout, GameNameText, &g_result);
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&f);
    Log("%s; %.1f ms (try %d of %d)", g_result.status, double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(f.QuadPart),
        g_tries, kLayoutTries);
#ifdef RUI_DEV_PROBE
    // Dev probe (test client G): the address map's own live lookup, a second reader of the same reflection, for every
    // entry that is one plain property. It runs the map's whole batch once (a few hundred ms), so test clients only.
    if (g_ready) {
        int asked = 0, agree = 0;
        char differ[320] = "";
        size_t used = 0;
        for (int e = 0; e < int(LayoutId::Count); ++e) {
            const LayoutEntry& entry = kLayoutEntries[e];
            if (!*entry.path || entry.add || strpbrk(entry.path, ".:")) continue;
            ++asked;
            const int32_t map = rui_addr::live_property_offset(entry.cls, entry.path);
            if (map >= 0 && uint32_t(map) == g_layout[e]) { ++agree; continue; }
            if (used < sizeof differ)
                used += size_t(snprintf(differ + used, sizeof differ - used, "%s%s 0x%x (map %d)", used ? ", " : "",
                                        entry.id, g_layout[e], map));
        }
        Log("layout probe: the address map's live_property_offset agrees on %d of %d plain entries%s%s", agree, asked,
            agree == asked ? "" : "; differ: ", differ);
    }
#endif
    if (!g_ready) memset(g_layout, 0, sizeof g_layout);
    return g_ready;
}

const char* LayoutStatus()
{
    if (!g_tried) return "layout: waiting for the first equipment window";
    return g_result.status;
}

#ifdef RUI_TESTING
void SetLayoutToExpectedForTesting()
{
    for (int e = 0; e < int(LayoutId::Count); ++e) g_layout[e] = kLayoutEntries[e].expect;
    g_test_member = 0x7A0;
    g_test_state = 0x590;
    g_ready = g_tried = true;
    snprintf(g_result.status, sizeof g_result.status, "layout: set to 1.005 for testing");
}
void ResetLayoutForTesting()
{
    memset(g_layout, 0, sizeof g_layout);
    g_test_member = g_test_state = 0;
    g_ready = g_tried = false;
    g_tries = g_calls_since = 0;
    g_last_window = nullptr;
    g_result = LayoutResult();
}
#endif

}  // namespace rui
