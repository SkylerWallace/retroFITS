#include "NativePortrait.h"
#include "PortraitCover.h"
#include "third_party/rebirth_addr/rebirth_addr.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace native_portrait {
namespace {

using namespace std::chrono_literals;

template<class T>
T Read(const void* object, std::size_t offset) {
    T value;
    std::memcpy(&value, static_cast<const std::byte*>(object) + offset, sizeof(value));
    return value;
}

bool Named(const void* object, std::size_t offset, const char* expected) {
    char name[128];
    return rebirth_addr::live_name(Read<std::uint32_t>(object, offset),
                                   Read<std::uint32_t>(object, offset + 4), name, sizeof(name)) &&
           _stricmp(name, expected) == 0;
}

// UE4.26 reflection layout, shared by the supported builds. Look up properties
// and parameters by name and check their reflected size before copying values.
void* Property(void* type, const char* name, bool inherited) {
    for (int depth = 0; type && depth < 32; ++depth) {
        auto* field = Read<void*>(type, 0x50);
        for (int i = 0; field && i < 4096; ++i, field = Read<void*>(field, 0x20)) {
            if (Named(field, 0x28, name)) return field;
        }
        type = inherited ? Read<void*>(type, 0x40) : nullptr;
    }
    return nullptr;
}

void* Function(void* object, const char* name) {
    if (!object) return nullptr;
    auto* type = Read<void*>(object, 0x10);
    for (int depth = 0; type && depth < 32; ++depth, type = Read<void*>(type, 0x40)) {
        auto* child = Read<void*>(type, 0x48);
        for (int i = 0; child && i < 4096; ++i, child = Read<void*>(child, 0x28)) {
            if (!Named(child, 0x18, name)) continue;
            auto* childClass = Read<void*>(child, 0x10);
            constexpr unsigned native = 0x400;
            if (childClass && Named(childClass, 0x18, "Function") &&
                (Read<unsigned>(child, 0xB0) & native)) return child;
        }
    }
    return nullptr;
}

int Offset(void* field, std::size_t expectedSize) {
    if (!field || Read<int>(field, 0x38) != 1 ||
        Read<int>(field, 0x3C) != static_cast<int>(expectedSize)) return -1;
    return Read<int>(field, 0x4C);
}

class Call {
public:
    Call(void* object, const char* name) : object_(object), function_(Function(object, name)), name_(name) {
        if (!function_) throw std::runtime_error(std::string("Missing Unreal function ") + name);
        size_ = Read<std::uint16_t>(function_, 0xB6);
        if (size_ > params_.size()) throw std::runtime_error(std::string("Oversized Unreal call ") + name);
    }

    template<class T>
    Call& Put(const char* name, const T& value) {
        std::memcpy(Parameter<T>(name), &value, sizeof(T));
        return *this;
    }

    template<class T>
    Call& PutOnly(const T& value) {
        auto* field = Read<void*>(function_, 0x50);
        if (size_ != sizeof(T) || !field || Read<void*>(field, 0x20) ||
            Offset(field, sizeof(T)) != 0) {
            throw std::runtime_error(std::string("Incompatible Unreal call ") + name_);
        }
        std::memcpy(params_.data(), &value, sizeof(T));
        return *this;
    }

    template<class T>
    T Get(const char* name) {
        T value;
        std::memcpy(&value, Parameter<T>(name), sizeof(T));
        return value;
    }

    void Invoke(Dispatch dispatch) { dispatch(object_, function_, params_.data()); }

private:
    template<class T>
    std::byte* Parameter(const char* name) {
        const auto offset = Offset(Property(function_, name, false), sizeof(T));
        if (offset < 0 || static_cast<std::size_t>(offset) + sizeof(T) > size_) {
            throw std::runtime_error(std::string("Incompatible Unreal parameter ") + name_ + "." + name);
        }
        return params_.data() + offset;
    }

    void* object_;
    void* function_;
    const char* name_;
    std::size_t size_;
    alignas(16) std::array<std::byte, 512> params_{};
};

template<class T>
T* ObjectProperty(void* object, const char* name) {
    if (!object) throw std::runtime_error(std::string("Missing Unreal object for ") + name);
    const auto offset = Offset(Property(Read<void*>(object, 0x10), name, true), sizeof(T));
    if (offset < 0) throw std::runtime_error(std::string("Incompatible Unreal property ") + name);
    return reinterpret_cast<T*>(static_cast<std::byte*>(object) + offset);
}

template<class T>
void SetProperty(void* object, const char* name, const T& value) {
    std::memcpy(ObjectProperty<T>(object, name), &value, sizeof(value));
}

void* DefaultObject(const char* type) {
    const auto name = std::string("Default__") + type;
    std::int32_t cursor = 0;
    auto* object = reinterpret_cast<void*>(rebirth_addr::live_find_instance(type, name.c_str(), cursor));
    if (!object) throw std::runtime_error(std::string("Missing Unreal default object ") + type);
    return object;
}

void* FindPlayableWorld(void* gameplay, Dispatch dispatch) {
    std::int32_t cursor = 0;
    while (auto* world = reinterpret_cast<void*>(rebirth_addr::live_find_instance("World", nullptr, cursor))) {
        if (!*ObjectProperty<void*>(world, "OwningGameInstance")) continue;
        Call player(gameplay, "GetPlayerController");
        player.Put("WorldContextObject", world).Put("PlayerIndex", 0).Invoke(dispatch);
        auto* controller = player.Get<void*>("ReturnValue");
        if (!controller) continue;
        auto* possessed = *ObjectProperty<void*>(controller, "Pawn");
        if (possessed && *ObjectProperty<void*>(controller, "PlayerCameraManager")) return world;
    }
    return nullptr;
}

bool TitleMenuVisible(void* gameInstance, Dispatch dispatch) {
    std::int32_t cursor = 0;
    while (auto* widget = reinterpret_cast<void*>(rebirth_addr::live_find_instance(
            "Startmenu_00_C", nullptr, cursor))) {
        auto* owner = Read<void*>(widget, 0x20);
        for (int depth = 0; owner && owner != gameInstance && depth < 16; ++depth) {
            owner = Read<void*>(owner, 0x20);
        }
        if (owner != gameInstance ||
            !rebirth_addr::live_object_valid(reinterpret_cast<std::uintptr_t>(widget))) continue;
        Call visibility(widget, "GetVisibility");
        visibility.Invoke(dispatch);
        const auto value = visibility.Get<std::uint8_t>("ReturnValue");
        if (value != 1 && value != 2 && *ObjectProperty<float>(widget, "RenderOpacity") > 0) return true;
    }
    return false;
}

void* FindTitleWorld(void* gameplay, void*& anchor, Dispatch dispatch) {
    std::int32_t cursor = 0;
    while (auto* world = reinterpret_cast<void*>(rebirth_addr::live_find_instance("World", nullptr, cursor))) {
        auto* package = Read<void*>(world, 0x20);
        if (!package || !Named(package, 0x18, "/Game/Level/Game/EndGame")) continue;
        auto* gameInstance = *ObjectProperty<void*>(world, "OwningGameInstance");
        if (!gameInstance || !TitleMenuVisible(gameInstance, dispatch)) continue;
        Call player(gameplay, "GetPlayerController");
        player.Put("WorldContextObject", world).Put("PlayerIndex", 0).Invoke(dispatch);
        auto* controller = player.Get<void*>("ReturnValue");
        if (!controller || !*ObjectProperty<void*>(controller, "PlayerCameraManager")) continue;
        Call target(controller, "GetViewTarget");
        target.Invoke(dispatch);
        anchor = target.Get<void*>("ReturnValue");
        if (anchor) return world;
    }
    return nullptr;
}

struct Vector { float x, y, z; };
struct Rotator { float pitch, yaw, roll; };
struct Color { float r, g, b, a; };
constexpr float radians = 3.14159265f / 180.0f;
constexpr std::size_t lightCount = 3;
using LightRig = std::array<Light, lightCount>;

struct alignas(16) Transform {
    float rotation[4]{0, 0, 0, 1};
    float translation[4]{};
    float scale[4]{1, 1, 1, 0};

    Transform(Vector location = {}, float pitch = 0, float yaw = 0, float roll = 0) :
        translation{location.x, location.y, location.z, 0} {
        const auto sp = std::sin(pitch * radians / 2), cp = std::cos(pitch * radians / 2);
        const auto sy = std::sin(yaw * radians / 2), cy = std::cos(yaw * radians / 2);
        const auto sr = std::sin(roll * radians / 2), cr = std::cos(roll * radians / 2);
        rotation[0] = cr * sp * sy - sr * cp * cy;
        rotation[1] = -cr * sp * cy - sr * cp * sy;
        rotation[2] = cr * cp * sy - sr * sp * cy;
        rotation[3] = cr * cp * cy + sr * sp * sy;
    }
};

using Quaternion = std::array<float, 4>;
Quaternion Rotation(const Transform& t) {
    return {t.rotation[0], t.rotation[1], t.rotation[2], t.rotation[3]};
}
Quaternion Inverse(const Quaternion& q) { return {-q[0], -q[1], -q[2], q[3]}; }
Quaternion Multiply(const Quaternion& a, const Quaternion& b) {
    return {a[3]*b[0] + a[0]*b[3] + a[1]*b[2] - a[2]*b[1],
            a[3]*b[1] - a[0]*b[2] + a[1]*b[3] + a[2]*b[0],
            a[3]*b[2] + a[0]*b[1] - a[1]*b[0] + a[2]*b[3],
            a[3]*b[3] - a[0]*b[0] - a[1]*b[1] - a[2]*b[2]};
}

struct String {
    const wchar_t* data;
    int length;
    int capacity;
};

void* AddComponent(void* actor, const char* typeName, bool deferred, Dispatch dispatch) {
    auto* type = reinterpret_cast<void*>(rebirth_addr::live_find_class(typeName));
    if (!type) throw std::runtime_error(std::string("Missing Unreal component ") + typeName);
    Call add(actor, "AddComponentByClass");
    add.Put("Class", type).Put("bManualAttachment", false).Put("RelativeTransform", Transform{})
       .Put("bDeferredFinish", deferred).Invoke(dispatch);
    auto* component = add.Get<void*>("ReturnValue");
    if (!component) throw std::runtime_error(std::string("Could not create Unreal component ") + typeName);
    return component;
}

struct ShowFlag { String name; bool enabled; };
struct FlagArray { const ShowFlag* flags; int count, capacity; };

template<std::size_t N>
constexpr ShowFlag DisableFlag(const wchar_t (&name)[N]) {
    return {{name, static_cast<int>(N), static_cast<int>(N)}, false};
}

void* ConfigureCamera(void* camera, bool nightGrade, Dispatch dispatch) {
    auto* capture = AddComponent(camera, "SceneCaptureComponent2D", true, dispatch);
    auto flags = std::array{
        DisableFlag(L"Fog"), DisableFlag(L"VolumetricFog"), DisableFlag(L"Atmosphere"),
        DisableFlag(L"VolumetricCloud"), DisableFlag(L"SkyLighting"), DisableFlag(L"AmbientCubemap"),
        DisableFlag(L"ScreenSpaceReflections"), DisableFlag(L"EyeAdaptation"),
    };
    flags.back().enabled = nightGrade;
    auto* settings = ObjectProperty<FlagArray>(capture, "ShowFlagSettings");
    Call finish(camera, "FinishAddComponent");
    finish.Put("Component", capture).Put("bManualAttachment", false).Put("RelativeTransform", Transform{});
    const auto original = *settings;
    *settings = {flags.data(), static_cast<int>(flags.size()), static_cast<int>(flags.size())};
    // Registration copies the flags into the view. Restore the engine-owned
    // TArray before the component can be destroyed or serialized.
    finish.Invoke(dispatch);
    *settings = original;
    return capture;
}

void ApplyNightGrade(void* capture, unsigned grade, LoadAsset load, Logger log) {
    auto* lookup = load(L"/Game/Lighting/LUT/1000-EASTC/1000-EASTC_night_HDR.1000-EASTC_night_HDR");
    if (!lookup) lookup = load(L"/RetroFITSNightGrade/GoldSaucerNight.GoldSaucerNight");
    bool volumeTexture = false;
    for (auto* type = lookup ? Read<void*>(lookup, 0x10) : nullptr; type; type = Read<void*>(type, 0x40)) {
        if (Named(type, 0x18, "VolumeTexture")) { volumeTexture = true; break; }
    }
    if (!volumeTexture) throw std::runtime_error("Gold lighting needs the stock night LUT or RetroFITSNightGrade");

    std::int32_t cursor = 0;
    auto* type = reinterpret_cast<void*>(rebirth_addr::live_find_instance("ScriptStruct", "PostProcessSettings", cursor));
    auto* field = Property(Read<void*>(capture, 0x10), "PostProcessSettings", true);
    const auto size = field ? Read<int>(field, 0x3C) : 0;
    const auto offset = Offset(field, size);
    if (!type || offset < 0 || size < 128 || size > 16384) {
        throw std::runtime_error("Unreal post-process settings unavailable for Gold lighting");
    }
    auto* settings = static_cast<std::byte*>(capture) + offset;
    const auto set = [=](const char* name, const auto& value) {
        const auto position = Offset(Property(type, name, false), sizeof(value));
        auto* bit = Property(type, (std::string("bOverride_") + name).c_str(), false);
        auto* cls = bit ? Read<void*>(bit, 8) : nullptr;
        if (position < 0 || position + static_cast<int>(sizeof(value)) > size ||
            !cls || !Named(cls, 0, "BoolProperty")) {
            throw std::runtime_error(std::string("Missing Gold post-process setting ") + name);
        }
        // Reflected FBoolProperty stores the byte offset and mask of packed override flags.
        const auto flag = Read<int>(bit, 0x4C) + Read<std::uint8_t>(bit, 0x79);
        const auto mask = Read<std::uint8_t>(bit, 0x7A);
        if (flag < 0 || flag >= size || !mask) {
            throw std::runtime_error(std::string("Invalid Gold post-process override ") + name);
        }
        std::memcpy(settings + position, &value, sizeof(value));
        settings[flag] |= static_cast<std::byte>(mask);
    };
    set("ColorCorrectionLookUpTable", lookup);
    set("AutoExposureMethod", std::uint8_t{2});
    set("WhiteTemp", 6500.f);
    set("WhiteTint", 0.f);
    set("VignetteIntensity", .333333f);
    set("ExposureBias", grade == 2 ? -3.2f : -4.f);
    SetProperty(capture, "PostProcessBlendWeight", 1.f);
    log("Native portrait applied the Gold Saucer night LUT\r\n");
}

struct Bone {
    std::wstring name;
    Transform transform;
};

std::vector<Bone> ReadPose(const std::filesystem::path& path) {
    if (!std::filesystem::is_regular_file(path)) return {};
    std::ifstream file(path);
    std::string line;
    if (!std::getline(file, line) || line != "bone\tx\ty\tz\tqx\tqy\tqz\tqw\tsx\tsy\tsz") {
        throw std::runtime_error("Invalid native portrait pose header");
    }
    std::vector<Bone> bones;
    while (std::getline(file, line)) {
        if (line.empty()) continue;
        std::istringstream row(line);
        std::string name, extra;
        std::array<float, 10> values{};
        if (!std::getline(row, name, '\t') || name.empty() || name.size() > 128 ||
            !std::all_of(values.begin(), values.end(), [&](float& value) {
                return static_cast<bool>(row >> value) && std::isfinite(value);
            }) || row >> extra || bones.size() >= 8192) {
            throw std::runtime_error("Invalid native portrait pose transform");
        }
        Bone bone{std::filesystem::u8path(name).wstring(), {}};
        std::copy_n(values.data(), 3, bone.transform.translation);
        std::copy_n(values.data() + 3, 4, bone.transform.rotation);
        std::copy_n(values.data() + 7, 3, bone.transform.scale);
        bones.push_back(std::move(bone));
    }
    if (bones.empty()) throw std::runtime_error("Native portrait pose contains no bones");
    return bones;
}

struct IncompatiblePose {};

struct SavedClip {
    std::wstring body, face;
    float seconds;
};

std::optional<SavedClip> ReadClip(const std::filesystem::path& directory) {
    std::ifstream metadata(directory / L"pose.tsv.metadata.tsv");
    std::string header, line;
    if (!std::getline(metadata, header) || !std::getline(metadata, line)) return {};
    if (!header.empty() && header.back() == '\r') header.pop_back();
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (header != "clip\tseconds\tmesh\tfacial_clip") return {};
    std::istringstream row(line);
    std::string body, time, mesh, face;
    if (!std::getline(row, body, '\t') || !std::getline(row, time, '\t') ||
        !std::getline(row, mesh, '\t')) return {};
    std::getline(row, face, '\t');
    const auto objectPath = [](std::string_view field) {
        constexpr std::string_view prefix = "AnimSequence ";
        if (field.substr(0, prefix.size()) != prefix) return std::wstring{};
        field.remove_prefix(prefix.size());
        if (field.empty() || field.front() != '/' ||
            field.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-/.") != field.npos) {
            return std::wstring{};
        }
        return std::wstring(field.begin(), field.end());
    };
    float seconds;
    std::istringstream timestamp(time);
    auto bodyPath = objectPath(body);
    if (bodyPath.empty() || !(timestamp >> seconds) || !(seconds >= 0.f) || !std::isfinite(seconds)) return {};
    return SavedClip{std::move(bodyPath), objectPath(face), seconds};
}

class MeshBones {
public:
    MeshBones(void* component, Dispatch dispatch) : dispatch_(dispatch),
        toName_(DefaultObject("KismetStringLibrary"), "Conv_StringToName"),
        index_(component, "GetBoneIndex"), transform_(component, "GetSocketTransform") {}

    std::uint64_t Name(const wchar_t* value) {
        const auto count = static_cast<int>(std::wcslen(value) + 1);
        toName_.Put("InString", String{value, count, count}).Invoke(dispatch_);
        return toName_.Get<std::uint64_t>("ReturnValue");
    }
    int Index(std::uint64_t key) {
        index_.Put("BoneName", key).Invoke(dispatch_);
        return index_.Get<int>("ReturnValue");
    }
    Transform Pose(std::uint64_t key, std::uint8_t space = 2) {
        transform_.Put("InSocketName", key).Put("TransformSpace", space).Invoke(dispatch_);
        return transform_.Get<Transform>("ReturnValue");
    }
    std::optional<Vector> Location(const wchar_t* name) {
        const auto key = Name(name);
        if (Index(key) < 0) return {};
        const auto pose = Pose(key, 0);
        return Vector{pose.translation[0], pose.translation[1], pose.translation[2]};
    }

private:
    Dispatch dispatch_;
    Call toName_, index_, transform_;
};

unsigned ApplyPose(void* component, const std::vector<Bone>& pose, Dispatch dispatch) {
    auto* strings = DefaultObject("KismetStringLibrary");
    Call toName(strings, "Conv_StringToName");
    Call index(component, "GetBoneIndex");
    Call transform(component, "SetBoneTransformByName");
    unsigned applied = 0;
    for (const auto& bone : pose) {
        const auto count = static_cast<int>(bone.name.size() + 1);
        toName.Put("InString", String{bone.name.c_str(), count, count}).Invoke(dispatch);
        const auto name = toName.Get<std::uint64_t>("ReturnValue");
        index.Put("BoneName", name).Invoke(dispatch);
        if (index.Get<int>("ReturnValue") < 0) continue;
        transform.Put("BoneName", name).Put("InTransform", bone.transform)
                 .Put("BoneSpace", std::uint8_t{1}).Invoke(dispatch);
        ++applied;
    }
    Call count(component, "GetNumBones");
    count.Invoke(dispatch);
    const auto expected = std::min(pose.size(), static_cast<std::size_t>(std::max(0, count.Get<int>("ReturnValue"))));
    if (!applied || applied * 4 < expected * 3) throw IncompatiblePose{};
    return applied;
}

class Stage {
public:
    Stage(Dispatch dispatch, void* gameplay, void* world)
        : dispatch_(dispatch), gameplay_(gameplay), world_(world) {}

    ~Stage() {
        for (auto it = actors_.rbegin(); it != actors_.rend(); ++it) {
            if (!*it || !rebirth_addr::live_object_valid(reinterpret_cast<std::uintptr_t>(*it))) continue;
            try {
                Call(*it, "K2_DestroyActor").Invoke(dispatch_);
            } catch (const std::exception&) {
                // Each spawned type inherits AActor::K2_DestroyActor, checked before spawning.
            }
        }
    }

    void* Spawn(const char* type, Vector location, float pitch = 0, float yaw = 0, float roll = 0) {
        auto slot = std::find(actors_.begin(), actors_.end(), nullptr);
        const auto cls = reinterpret_cast<void*>(rebirth_addr::live_find_class(type));
        if (!cls || slot == actors_.end() || !Function(DefaultObject(type), "K2_DestroyActor")) {
            throw std::runtime_error(std::string("Could not stage Unreal actor ") + type);
        }
        const Transform transform(location, pitch, yaw, roll);
        Call begin(gameplay_, "BeginDeferredActorSpawnFromClass");
        begin.Put("WorldContextObject", world_).Put("ActorClass", cls).Put("SpawnTransform", transform)
             .Put("CollisionHandlingOverride", std::uint8_t{1}).Invoke(dispatch_);
        auto* actor = begin.Get<void*>("ReturnValue");
        if (!actor) throw std::runtime_error(std::string("Could not spawn Unreal actor ") + type);
        *slot = actor;
        Call finish(gameplay_, "FinishSpawningActor");
        finish.Put("Actor", actor).Put("SpawnTransform", transform).Invoke(dispatch_);
        return actor;
    }

    void AddLight(Vector center, float elevation, float heading, const Light& setting, void* math) {
        if (setting.intensity <= 0) return;
        const auto [front, side, height, tilt, turn, roll, intensity, kelvin, radius, red, green, blue, shadows] = setting;
        const auto forwardX = std::cos(heading * radians);
        const auto forwardY = std::sin(heading * radians);
        const Vector position{center.x + forwardX * front - forwardY * side,
                              center.y + forwardY * front + forwardX * side,
                              center.z + height + std::sin(elevation * radians) * front};
        const auto spot = kelvin > 0;
        auto* actor = Spawn(spot ? "SpotLight" : "PointLight", position);
        auto* light = *ObjectProperty<void*>(actor, spot ? "SpotLightComponent" : "PointLightComponent");
        Call(light, "SetMobility").Put("NewMobility", std::uint8_t{2}).Invoke(dispatch_);
        // The spotlight root has its own default rotation. Set the actor's
        // world rotation after spawning and making the root movable.
        Color color{red, green, blue, 1};
        if (spot) {
            Call(actor, "K2_SetActorRotation").Put("NewRotation",
                Rotator{-elevation + tilt, heading + 180.f + turn, roll})
                .Put("bTeleportPhysics", true).Invoke(dispatch_);
            Call temperature(math, "LinearColor_SetTemperature");
            temperature.Put("InOutColor", color).Put("InTemperature", kelvin).Invoke(dispatch_);
            color = temperature.Get<Color>("InOutColor");
        }
        Call(light, "SetAttenuationRadius").Put("NewRadius", radius).Invoke(dispatch_);
        Call(light, "SetCastShadows").Put("bNewValue", shadows != 0).Invoke(dispatch_);
        Call(light, "SetLightColor").Put("NewLightColor", color).Put("bSRGB", false).Invoke(dispatch_);
        Call(light, "SetIntensity").Put("NewIntensity", intensity).Invoke(dispatch_);
    }

private:
    Dispatch dispatch_;
    void* gameplay_;
    void* world_;
    std::array<void*, 3 + lightCount> actors_{};
};

struct PortraitFraming {
    float width = 104.f;
    float headX = .485f;
    float headY = .19f;
    float yaw = 0.f;
    float slope = .045f;
};

struct Shot {
    Stage stage;
    void* world;
    void* model = nullptr;
    void* component = nullptr;
    void* poseComponent = nullptr;
    void* face = nullptr;
    void* combined = nullptr;
    void* physics = nullptr;
    enum class Phase { Orienting, Settling, UpdatingPose, Ready, Failed } phase = Phase::Orienting;
    std::chrono::steady_clock::time_point nextUpdate{}, ready{};
    unsigned orientationAttempts = 0;
    unsigned physicsAttempts = 0;
    unsigned poseUpdateAttempts = 0;
    bool reoriented = false;
    std::vector<std::pair<std::uint64_t, Vector>> motionBones;
    unsigned motionSamples = 0;
    std::filesystem::path output;
    PortraitFraming framing;
};

void PlayFrame(void* component, void* animation, float seconds, Dispatch dispatch) {
    Call(component, "PlayAnimation").Put("NewAnimToPlay", animation).Put("bLooping", false).Invoke(dispatch);
    Call(component, "SetPlayRate").Put("Rate", 0.f).Invoke(dispatch);
    Call(component, "SetPosition").Put("InPos", seconds).Put("bFireNotifies", false).Invoke(dispatch);
}

bool CompatibleClip(void* mesh, void* animation) {
    if (!animation) return false;
    for (auto* type = Read<void*>(animation, 0x10); type; type = Read<void*>(type, 0x40)) {
        if (Named(type, 0x18, "AnimSequence")) {
            const auto skeleton = *ObjectProperty<void*>(mesh, "Skeleton");
            return skeleton && *ObjectProperty<void*>(animation, "Skeleton") == skeleton;
        }
    }
    return false;
}

std::unique_ptr<Shot> Prepare(void* gameplay, void* world, void* anchor, void* mesh,
                             unsigned slot, const std::vector<Bone>& pose, const std::optional<SavedClip>& clip,
                             Dispatch dispatch, LoadAsset load, Logger log) {
    auto shot = std::unique_ptr<Shot>(new Shot{Stage(dispatch, gameplay, world), world});
    // Use the current map's coordinates. An absolute position can land inside
    // unrelated terrain after Rebirth loads a new field or shifts its origin.
    Call location(anchor, "K2_GetActorLocation");
    location.Invoke(dispatch);
    auto stageOrigin = location.Get<Vector>("ReturnValue");
    stageOrigin.x += 1500.f * static_cast<float>(slot);
    stageOrigin.z += 6000;
    auto* model = shot->stage.Spawn("SkeletalMeshActor", stageOrigin);
    Call(model, "SetActorEnableCollision").Put("bNewActorEnableCollision", false).Invoke(dispatch);
    auto* component = *ObjectProperty<void*>(model, "SkeletalMeshComponent");
    const auto setMesh = [&](void* skinned) {
        Call(skinned, "SetSkeletalMesh").Put("NewMesh", mesh).Put("bReinitPose", true).Invoke(dispatch);
        Call(skinned, "SetForcedLOD").Put("InNewForcedLOD", 1).Invoke(dispatch);
    };
    setMesh(component);
    SetProperty(component, "VisibilityBasedAnimTickOption", std::uint8_t{0});
    bool animated = false;
    if (clip) {
        try {
            auto* animation = load(clip->body.c_str());
            if (CompatibleClip(mesh, animation)) {
                PlayFrame(component, animation, clip->seconds, dispatch);
                animated = true;
                log("Native portrait evaluated the saved animation frame\r\n");
                if (!clip->face.empty()) {
                    auto* animationFace = load(clip->face.c_str());
                    MeshBones bones(component, dispatch);
                    if (CompatibleClip(mesh, animationFace) && bones.Index(bones.Name(L"C_FaceBase_a")) >= 0) {
                        auto* source = shot->stage.Spawn("SkeletalMeshActor", stageOrigin);
                        Call(source, "SetActorEnableCollision").PutOnly(false).Invoke(dispatch);
                        Call(source, "SetActorHiddenInGame").PutOnly(true).Invoke(dispatch);
                        auto* face = *ObjectProperty<void*>(source, "SkeletalMeshComponent");
                        setMesh(face);
                        SetProperty(face, "VisibilityBasedAnimTickOption", std::uint8_t{0});
                        PlayFrame(face, animationFace, clip->seconds, dispatch);
                        auto* output = AddComponent(model, "PoseableMeshComponent", false, dispatch);
                        setMesh(output);
                        SetProperty(output, "VisibilityBasedAnimTickOption", std::uint8_t{0});
                        shot->face = face;
                        shot->combined = output;
                    }
                }
            }
        } catch (const std::exception& error) {
            log((std::string("Native portrait could not initialize the saved animation: ") + error.what() + "\r\n").c_str());
        }
        if (!animated) log("Native portrait using snapshot bones for the saved pose\r\n");
    }
    if (!animated && !pose.empty()) {
        auto* poseable = AddComponent(model, "PoseableMeshComponent", false, dispatch);
        setMesh(poseable);
        SetProperty(poseable, "VisibilityBasedAnimTickOption", std::uint8_t{0});
        const auto applied = ApplyPose(poseable, pose, dispatch);
        Call(component, "SetMasterPoseComponent").Put("NewMasterBoneComponent", poseable)
            .Put("bForceUpdate", true).Invoke(dispatch);
        Call(poseable, "SetVisibility").Put("bNewVisibility", false).Invoke(dispatch);
        shot->poseComponent = poseable;
        log(("Native portrait staged " + std::to_string(applied) + " posed bones\r\n").c_str());
    }
    shot->model = model;
    shot->component = component;
    if (animated && rebirth_addr::live_find_class("SQEX_KBD_Component")) {
        try {
            auto* physics = AddComponent(model, "SQEX_KBD_Component", true, dispatch);
            Call(model, "FinishAddComponent").Put("Component", physics).Put("bManualAttachment", false)
                .Put("RelativeTransform", Transform{}).Invoke(dispatch);
            Call(physics, "SQEX_Bonamik_SetEnable").PutOnly(false).Invoke(dispatch);
            shot->physics = physics;
        } catch (const std::exception& error) {
            log((std::string("Native portrait secondary physics unavailable: ") + error.what() + "\r\n").c_str());
        }
    }
    Call(model, "PrestreamTextures").Put("Seconds", 15.f).Put("bEnableStreaming", true)
        .Put("CinematicTextureGroups", 0).Invoke(dispatch);
    Call(model, "SetActorHiddenInGame").PutOnly(true).Invoke(dispatch);
    log("Native portrait requested texture prestreaming\r\n");
    shot->nextUpdate = std::chrono::steady_clock::now() + 250ms;
    shot->ready = std::chrono::steady_clock::now() + 2s;
    return shot;
}

std::optional<float> Heading(float x, float y) {
    if (x * x + y * y <= .01f) return std::nullopt;
    return std::atan2(y, x) / radians;
}

PortraitFraming FramingFor(std::string_view character) {
    if (character == "aerith" || character == "yuffie") return {94.f};
    if (character == "redXIII") return {103.f, .40f, .59f, 22.f, .18f};
    if (character == "caitSith") return {78.f};
    return {};
}

template<class BoneLocation>
std::optional<float> FaceChestHeading(BoneLocation bone) {
    const auto leftEye = bone(L"L_Eye"), rightEye = bone(L"R_Eye"), nose = bone(L"C_Nose_a");
    const auto left = bone(L"L_Shoulder_a"), right = bone(L"R_Shoulder_a");
    const auto face = leftEye && rightEye && nose ?
        Heading(nose->x - (leftEye->x + rightEye->x) / 2,
                nose->y - (leftEye->y + rightEye->y) / 2) : std::nullopt;
    const auto chest = left && right ? Heading(right->y - left->y, left->x - right->x) : std::nullopt;
    if (!face) return chest;
    if (!chest) return face;
    auto difference = std::remainder(*chest - *face, 360.f);
    if (std::abs(difference) > 90.f) difference -= std::copysign(180.f, difference);
    return *face + difference / 2;
}

std::optional<float> ShotHeading(const Shot& shot, Dispatch dispatch) {
    MeshBones bones(shot.poseComponent ? shot.poseComponent : shot.component, dispatch);
    return FaceChestHeading([&](const wchar_t* name) { return bones.Location(name); });
}

void RotateModel(Shot& shot, float heading, Dispatch dispatch) {
    Call read(shot.model, "K2_GetActorRotation");
    read.Invoke(dispatch);
    auto rotation = read.Get<Rotator>("ReturnValue");
    rotation.yaw -= heading;
    Call(shot.model, "K2_SetActorRotation").Put("NewRotation", rotation)
        .Put("bTeleportPhysics", true).Invoke(dispatch);
}

struct NameArray { const std::uint64_t* elements; int count, capacity; };

bool EnablePhysics(Shot& shot, Dispatch dispatch) {
    Call groups(shot.physics, "SQEX_Bonamik_GetNumGroups");
    groups.Invoke(dispatch);
    const auto count = groups.Get<int>("ReturnValue");
    if (count <= 0 || count > 1024) return false;
    Call getName(shot.physics, "SQEX_Bonamik_GetGroupName");
    std::vector<std::uint64_t> names;
    for (int i = 0; i < count; ++i) {
        getName.Put("idx", i).Invoke(dispatch);
        names.push_back(getName.Get<std::uint64_t>("ReturnValue"));
    }
    Call(shot.physics, "SQEX_Bonamik_SetAutoDisable").PutOnly(false).Invoke(dispatch);
    Call(shot.physics, "SQEX_Bonamik_SetEnable").PutOnly(true).Invoke(dispatch);
    Call(shot.physics, "SQEX_Bonamik_SetWorldWindScale").Put("Groups", NameArray{names.data(), count, count})
        .Put("Scale", 0.f).Put("PropagationMode", std::uint8_t{1}).Invoke(dispatch);
    Call(shot.physics, "SQEX_Bonamik_SetFrozenState").PutOnly(false).Invoke(dispatch);
    Call enabled(shot.physics, "SQEX_Bonamik_IsEnable");
    enabled.Invoke(dispatch);
    return enabled.Get<bool>("ReturnValue");
}

void FindMotionBones(Shot& shot, Dispatch dispatch) {
    Call count(shot.component, "GetNumBones"), name(shot.component, "GetBoneName");
    count.Invoke(dispatch);
    MeshBones bones(shot.component, dispatch);
    shot.motionBones.clear();
    for (int i = 0, total = count.Get<int>("ReturnValue"); i < total; ++i) {
        name.Put("BoneIndex", i).Invoke(dispatch);
        const auto key = name.Get<std::uint64_t>("ReturnValue");
        char text[128];
        if (!rebirth_addr::live_name(static_cast<std::uint32_t>(key), static_cast<std::uint32_t>(key >> 32),
                                     text, sizeof(text))) continue;
        _strlwr_s(text, sizeof(text));
        const std::string_view label(text);
        if (label.find("hair") == label.npos && label.find("skirt") == label.npos &&
            label.find("cloth") == label.npos && label.find("coat") == label.npos) continue;
        const auto pose = bones.Pose(key);
        shot.motionBones.push_back({key, {pose.translation[0], pose.translation[1], pose.translation[2]}});
    }
}

void SampleMotion(Shot& shot, Dispatch dispatch) {
    if (shot.motionBones.empty()) return;
    MeshBones bones(shot.component, dispatch);
    bool moved = false;
    for (auto& [name, previous] : shot.motionBones) {
        const auto transform = bones.Pose(name);
        const Vector current{transform.translation[0], transform.translation[1], transform.translation[2]};
        moved |= std::abs(current.x - previous.x) + std::abs(current.y - previous.y) +
                 std::abs(current.z - previous.z) > .01f;
        previous = current;
    }
    if (moved) ++shot.motionSamples;
}

void CombineFace(Shot& shot, Dispatch dispatch);

void FinishPose(Shot& shot, std::chrono::steady_clock::time_point now, Dispatch dispatch) {
    if (!shot.combined) {
        shot.phase = Shot::Phase::Ready;
        return;
    }
    CombineFace(shot, dispatch);
    // The poseable component rebuilds its evaluated transforms on a subsequent game tick.
    shot.phase = Shot::Phase::UpdatingPose;
    shot.nextUpdate = now + 75ms;
}

bool CombinedPoseEvaluated(Shot& shot, Dispatch dispatch) {
    MeshBones body(shot.component, dispatch), combined(shot.combined, dispatch);
    for (const auto* landmark : {L"C_Head_a", L"L_Hand_a", L"R_Hand_a", L"L_Shoulder_a", L"R_Shoulder_a"}) {
        const auto bone = body.Name(landmark);
        if (body.Index(bone) < 0) continue;
        const auto source = body.Pose(bone), result = combined.Pose(bone);
        float difference = 0.f;
        for (int axis = 0; axis < 3; ++axis) difference += std::abs(source.translation[axis] - result.translation[axis]);
        if (difference > .2f) return false;
    }
    return true;
}

void AdvanceShot(Shot& shot, std::chrono::steady_clock::time_point now, Dispatch dispatch, Logger log) {
    using Phase = Shot::Phase;
    if (shot.phase == Phase::UpdatingPose) {
        if (!CombinedPoseEvaluated(shot, dispatch)) {
            if (++shot.poseUpdateAttempts < 20) {
                shot.nextUpdate = now + 50ms;
                return;
            }
            // The body retains its saved animation and settled cloth even if the facial overlay fails.
            shot.combined = nullptr;
            log("Native portrait rendered the settled body without its combined facial pose\r\n");
        }
        shot.phase = Phase::Ready;
        return;
    }
    if (shot.phase == Phase::Orienting) {
        const auto heading = ShotHeading(shot, dispatch);
        if (heading && std::abs(*heading) > 2.f && shot.orientationAttempts++ < 12) {
            RotateModel(shot, *heading, dispatch);
            shot.nextUpdate = now + 50ms;
            return;
        }
        if (heading) log(("Native portrait model facing after rotation: " + std::to_string(*heading) + " degrees\r\n").c_str());
        if (!shot.physics) {
            FinishPose(shot, now, dispatch);
        } else if (EnablePhysics(shot, dispatch)) {
            FindMotionBones(shot, dispatch);
            shot.ready = now + 2s;
            shot.nextUpdate = now + 125ms;
            shot.phase = Phase::Settling;
            log("Native portrait enabled secondary physics after rotating the model\r\n");
        } else if (++shot.physicsAttempts >= 12) {
            log("Native portrait mesh has no active secondary physics groups\r\n");
            FinishPose(shot, now, dispatch);
        } else {
            shot.nextUpdate = now + 125ms;
        }
        return;
    }
    SampleMotion(shot, dispatch);
    if (now < shot.ready) {
        shot.nextUpdate = std::min(now + 125ms, shot.ready);
        return;
    }
    Call(shot.physics, "SQEX_Bonamik_SetFrozenState").PutOnly(true).Invoke(dispatch);
    const auto heading = ShotHeading(shot, dispatch);
    if (heading && std::abs(*heading) > 8.f && !shot.reoriented) {
        Call(shot.physics, "SQEX_Bonamik_SetEnable").PutOnly(false).Invoke(dispatch);
        shot.phase = Phase::Orienting;
        shot.orientationAttempts = 0;
        shot.physicsAttempts = 0;
        shot.reoriented = true;
        shot.nextUpdate = now + 25ms;
        return;
    }
    if (heading && std::abs(*heading) > 12.f) {
        throw std::runtime_error("The portrait model lost its facing after physics settled");
    }
    log(("Native portrait froze settled secondary physics after two seconds, movement samples: " +
         std::to_string(shot.motionSamples) + "\r\n").c_str());
    FinishPose(shot, now, dispatch);
}

void CombineFace(Shot& shot, Dispatch dispatch) {
    MeshBones body(shot.component, dispatch), face(shot.face, dispatch);
    Call count(shot.component, "GetNumBones"), name(shot.component, "GetBoneName"),
         parent(shot.component, "GetParentBone"), set(shot.combined, "SetBoneTransformByName");
    const auto faceRoot = body.Name(L"C_FaceBase_a");
    parent.Put("BoneName", faceRoot).Invoke(dispatch);
    const auto anchor = parent.Get<std::uint64_t>("ReturnValue");
    const auto bodyAnchor = body.Pose(anchor), faceAnchor = face.Pose(anchor);
    const auto delta = Multiply(Rotation(bodyAnchor), Inverse(Rotation(faceAnchor)));
    const auto undo = Inverse(delta);
    std::unordered_set<std::uint64_t> branch{faceRoot};
    count.Invoke(dispatch);
    for (int i = 0, total = count.Get<int>("ReturnValue"); i < total; ++i) {
        name.Put("BoneIndex", i).Invoke(dispatch);
        const auto key = name.Get<std::uint64_t>("ReturnValue");
        parent.Put("BoneName", key).Invoke(dispatch);
        const bool facial = branch.count(key) || branch.count(parent.Get<std::uint64_t>("ReturnValue"));
        auto transform = facial ? face.Pose(key) : body.Pose(key);
        if (facial) {
            branch.insert(key);
            const Quaternion translation{transform.translation[0] - faceAnchor.translation[0],
                                         transform.translation[1] - faceAnchor.translation[1],
                                         transform.translation[2] - faceAnchor.translation[2], 0.f};
            const auto offset = Multiply(Multiply(delta, translation), undo);
            for (int axis = 0; axis < 3; ++axis) transform.translation[axis] = bodyAnchor.translation[axis] + offset[axis];
            const auto rotation = Multiply(delta, Rotation(transform));
            std::copy(rotation.begin(), rotation.end(), transform.rotation);
        }
        set.Put("BoneName", key).Put("InTransform", transform).Put("BoneSpace", std::uint8_t{1}).Invoke(dispatch);
    }
}

void Capture(Shot& shot, const LightRig& lights, int captureSize, unsigned nightGrade,
             Dispatch dispatch, LoadAsset load, Logger log) {
    if (shot.combined) {
        Call(shot.component, "SetVisibility").Put("bNewVisibility", false).Invoke(dispatch);
    }
    Call(shot.model, "SetActorHiddenInGame").PutOnly(false).Invoke(dispatch);
    auto* rendering = DefaultObject("KismetRenderingLibrary");
    auto& stage = shot.stage;
    const auto& directory = shot.output;
    const auto& framing = shot.framing;
    auto* world = shot.world;
    auto* system = DefaultObject("KismetSystemLibrary");
    auto* visible = shot.combined ? shot.combined : shot.component;
    Call bounds(system, "GetComponentBounds");
    bounds.Put("Component", visible).Invoke(dispatch);
    auto center = bounds.Get<Vector>("Origin");
    auto extent = bounds.Get<Vector>("BoxExtent");
    MeshBones bones(shot.poseComponent ? shot.poseComponent : visible, dispatch);
    const auto bone = [&](const wchar_t* name) { return bones.Location(name); };
    const auto heading = FaceChestHeading(bone).value_or(0.f);
    const auto head = bone(L"C_Head_a");
    if (shot.poseComponent) {
        const auto left = bone(L"L_Foot_a");
        const auto right = bone(L"R_Foot_a");
        if (head && left && right) {
            const auto feet = std::min(left->z, right->z);
            const auto height = head->z - feet;
            if (height >= 35 && height < 300) {
                const auto hip = bone(L"C_Hip_a").value_or(*head);
                center = {(head->x + hip.x) / 2, (head->y + hip.y) / 2, (head->z + feet) / 2 + height * .035f};
                extent = {height * .24f, height * .49f, height * .69f};
            }
        }
    }
    if (!std::isfinite(extent.x) || !std::isfinite(extent.y) || !std::isfinite(extent.z) ||
        extent.z < 5 || std::max({extent.x, extent.y, extent.z}) > 1000) {
        throw std::runtime_error("Portrait mesh has invalid render bounds");
    }
    // The old studio cropped a square equal to 40% of a 45-degree viewport's width.
    // Render that square directly at the same distance and place the head at the same position in it.
    const auto halfFrame = head ? .4f * std::tan(45.f * radians / 2) : std::tan(40.f * radians / 2);
    const auto fieldOfView = 2 * std::atan(halfFrame) / radians;
    const auto distance = head ? framing.width / (2 * halfFrame)
                               : extent.x + std::max(extent.z, extent.y) * 1.14f / halfFrame;
    constexpr float lightElevation = 4.f;
    const auto elevation = head ? std::atan(framing.slope) / radians : lightElevation;
    const auto direction = head ? heading + framing.yaw : heading;
    const auto pitch = elevation * radians;
    const auto yaw = direction * radians;
    const auto forwardX = std::cos(yaw);
    const auto forwardY = std::sin(yaw);
    auto aim = center;
    if (head) {
        const auto right = (.5f - framing.headX) * framing.width;
        const auto up = (framing.headY - .5f) * framing.width;
        aim = {head->x + forwardY * right - forwardX * std::sin(pitch) * up,
               head->y - forwardX * right - forwardY * std::sin(pitch) * up,
               head->z + std::cos(pitch) * up};
    }
    log((std::string("Native portrait framing: ") + (head ? "head anchor" : "render bounds") +
         ", field of view " + std::to_string(fieldOfView) + ", face and chest heading " +
         std::to_string(heading) + "\r\n").c_str());
    auto* camera = stage.Spawn("SceneCapture2D",
        {aim.x + distance * std::cos(pitch) * forwardX,
         aim.y + distance * std::cos(pitch) * forwardY, aim.z + distance * std::sin(pitch)},
        -elevation, direction + 180.f);
    auto* capture = ConfigureCamera(camera, nightGrade != 0, dispatch);
    SetProperty(capture, "PrimitiveRenderMode", std::uint8_t{2}); // PRM_UseShowOnlyList
    SetProperty(capture, "CaptureSource", std::uint8_t{0}); // scene color and inverse opacity
    SetProperty(capture, "FOVAngle", fieldOfView);
    Call(capture, "ShowOnlyComponent").Put("InComponent", visible).Invoke(dispatch);

    auto* math = DefaultObject("KismetMathLibrary");
    for (const auto& light : lights) stage.AddLight(center, lightElevation, heading, light, math);

    const auto path = directory.wstring();
    const auto length = static_cast<int>(path.size() + 1);
    const auto save = [&](const wchar_t* name, std::uint8_t format) {
        Call create(rendering, "CreateRenderTarget2D");
        create.Put("WorldContextObject", world).Put("Width", captureSize).Put("Height", captureSize)
              .Put("Format", format).Put("ClearColor", Color{0, 0, 0, 1}).Invoke(dispatch);
        auto* target = create.Get<void*>("ReturnValue");
        if (!target) throw std::runtime_error("Could not create the portrait render target");
        SetProperty(capture, "TextureTarget", target);
        Call(capture, "CaptureScene").Invoke(dispatch);
        const auto count = static_cast<int>(std::wcslen(name) + 1);
        Call(rendering, "ExportRenderTarget").Put("WorldContextObject", world)
            .Put("TextureRenderTarget", target).Put("FilePath", String{path.c_str(), length, length})
            .Put("FileName", String{name, count, count}).Invoke(dispatch);
        SetProperty<void*>(capture, "TextureTarget", nullptr);
        if (!std::filesystem::is_regular_file(directory / name)) {
            throw std::runtime_error("Unreal did not export the portrait render target");
        }
    };
    save(L"scene.png", 3); // RTF_RGBA8_SRGB, preserves inverse opacity
    if (nightGrade) {
        SetProperty(capture, "CaptureSource", std::uint8_t{4}); // scene depth
        save(L"depth.hdr", 6);
        ApplyNightGrade(capture, nightGrade, load, log);
        SetProperty(capture, "CaptureSource", std::uint8_t{2}); // final color with post-processing
        save(L"graded.png", 3);
    } else {
        save(L"color.hdr", 6); // RTF_RGBA16f, avoids clipping bright lights to 8-bit RGB
    }
}

enum class State { Idle, Waiting, Running, Complete, Failed, Incompatible };
enum class Operation { Stage, Render };
struct Command {
    Operation operation;
    unsigned slot;
    std::filesystem::path output;
    std::string mesh;
    std::vector<Bone> pose;
    std::optional<SavedClip> clip;
    PortraitFraming framing;
    LightRig lights{};
    int captureSize = 0;
    unsigned nightGrade = 0;
    std::chrono::steady_clock::time_point submitted;
    double titleWaitSeconds = 0;
};

bool Finished(State value) {
    return value == State::Complete || value == State::Failed || value == State::Incompatible;
}
std::mutex mutex;
std::condition_variable changed;
State state = State::Idle;
Command command{};
bool startupTimedOut = false;
// Keep the staged actors on the game thread. DLL teardown must never
// dispatch Unreal calls if the process exits with a capture in flight.
std::array<Shot*, residentLimit> shots{};
void* batchWorld = nullptr;
std::chrono::steady_clock::time_point nextAttempt;
portrait_cover::Progress progress;
void* coveredGameInstance = nullptr;
bool coverWasShown = false;
std::chrono::steady_clock::time_point nextCoverUpdate;

void UpdateCover(Logger log) {
    nextCoverUpdate = std::chrono::steady_clock::now() + 250ms;
    portrait_cover::Progress current;
    {
        std::lock_guard lock(mutex);
        current = progress;
    }
    if (portrait_cover::Update(current) && !coverWasShown) {
        coverWasShown = true;
        log("Native portrait generation cover shown\r\n");
    }
}

void CloseCover(Logger log) {
    portrait_cover::Close();
    coveredGameInstance = nullptr;
    if (std::exchange(coverWasShown, false)) log("Native portrait generation cover dismissed\r\n");
}

void RefreshCover(Dispatch dispatch, Logger log) {
    if (!coveredGameInstance || std::chrono::steady_clock::now() < nextCoverUpdate) return;
    try {
        if (rebirth_addr::live_object_valid(reinterpret_cast<std::uintptr_t>(coveredGameInstance)) &&
            TitleMenuVisible(coveredGameInstance, dispatch)) {
            UpdateCover(log);
            return;
        }
    } catch (const std::exception& error) {
        log((std::string("Native portrait cover check failed: ") + error.what() + "\r\n").c_str());
    }
    CloseCover(log);
}

unsigned Submit(Command next, double* titleWaitSeconds = nullptr) {
    std::unique_lock lock(mutex);
    if (startupTimedOut) return 2;
    if (state != State::Idle) return 1;
    next.submitted = std::chrono::steady_clock::now();
    command = std::move(next);
    nextAttempt = {};
    state = State::Waiting;
    const auto deadline = command.submitted + 600s;
    while (!Finished(state)) {
        if (state == State::Running) {
            changed.wait(lock, [] { return state != State::Running; });
        } else if (!changed.wait_until(lock, deadline, [] { return state == State::Running || Finished(state); })) {
            startupTimedOut = true;
            state = State::Idle;
            return 2;
        }
    }
    if (titleWaitSeconds) *titleWaitSeconds = command.titleWaitSeconds;
    const auto result = state == State::Complete ? 0u : state == State::Incompatible ? 3u : 1u;
    state = State::Idle;
    return result;
}

void AdvanceShots(std::chrono::steady_clock::time_point now, Dispatch dispatch, Logger log) {
    for (auto* shot : shots) {
        if (!shot || shot->phase == Shot::Phase::Ready || shot->phase == Shot::Phase::Failed ||
            now < shot->nextUpdate) continue;
        if (!rebirth_addr::live_object_valid(reinterpret_cast<std::uintptr_t>(shot->model)) ||
            !rebirth_addr::live_object_valid(reinterpret_cast<std::uintptr_t>(shot->component)) ||
            (shot->physics && !rebirth_addr::live_object_valid(reinterpret_cast<std::uintptr_t>(shot->physics)))) {
            shot->phase = Shot::Phase::Failed;
            continue;
        }
        try {
            AdvanceShot(*shot, now, dispatch, log);
        } catch (const std::exception& error) {
            shot->phase = Shot::Phase::Failed;
            log((std::string("Native portrait could not settle the model: ") + error.what() + "\r\n").c_str());
        }
    }
}

}

void ReportProgress(std::size_t total, std::size_t finished, std::size_t failed) {
    std::lock_guard lock(mutex);
    progress = {total, finished, failed};
}

unsigned StageShot(unsigned slot, const char* mesh, const char* character, const wchar_t* directory,
                   std::size_t directoryLength, double* titleWaitSeconds) {
    if (slot >= residentLimit) return 1;
    try {
        Command next{};
        next.operation = Operation::Stage;
        next.slot = slot;
        next.mesh = mesh;
        next.output = std::wstring(directory, directoryLength);
        next.pose = ReadPose(next.output / L"pose.tsv");
        if (!next.pose.empty()) next.clip = ReadClip(next.output);
        next.framing = FramingFor(character);
        return Submit(std::move(next), titleWaitSeconds);
    } catch (const std::exception&) {
        return 1;
    }
}

unsigned Render(unsigned slot, const Light* lights, std::size_t count, int captureSize, unsigned nightGrade) {
    if (slot >= residentLimit || !count || count > lightCount || captureSize <= 0 || captureSize > 4096) return 1;
    Command next{};
    next.operation = Operation::Render;
    next.slot = slot;
    next.captureSize = captureSize;
    next.nightGrade = nightGrade;
    std::copy_n(lights, count, next.lights.begin());
    return Submit(std::move(next));
}

void Pump(Dispatch dispatch, LoadMesh loadMesh, LoadAsset loadAsset, Logger log) {
    static bool pumping = false;
    if (std::exchange(pumping, true)) return;
    struct ResetPump { bool& active; ~ResetPump() { active = false; } } reset{pumping};
    RefreshCover(dispatch, log);
    const auto now = std::chrono::steady_clock::now();
    if (batchWorld) AdvanceShots(now, dispatch, log);
    {
        std::unique_lock lock(mutex, std::try_to_lock);
        if (!lock || state != State::Waiting || now < nextAttempt) return;
        const auto* shot = shots[command.slot];
        if (command.operation == Operation::Render && shot && shot->phase != Shot::Phase::Failed &&
            (shot->phase != Shot::Phase::Ready || now < shot->ready)) return;
        state = State::Running;
    }
    auto result = State::Failed;
    auto& shot = shots[command.slot];
    try {
        auto* gameplay = DefaultObject("GameplayStatics");
        void* anchor = nullptr;
        auto* world = FindTitleWorld(gameplay, anchor, dispatch);
        if (command.operation == Operation::Render) {
            if (!shot || shot->phase == Shot::Phase::Failed || world != shot->world ||
                !rebirth_addr::live_object_valid(reinterpret_cast<std::uintptr_t>(shot->model)) ||
                !rebirth_addr::live_object_valid(reinterpret_cast<std::uintptr_t>(shot->component))) {
                throw std::runtime_error("The title-menu portrait stage is unavailable");
            }
            Capture(*shot, command.lights, command.captureSize, command.nightGrade, dispatch, loadAsset, log);
            result = State::Complete;
        } else if (!world && !batchWorld) {
            nextAttempt = now + 500ms;
            result = State::Waiting;
        } else {
            if (!world || (batchWorld && world != batchWorld) || shot) {
                throw std::runtime_error("The title menu changed during portrait generation");
            }
            if (!batchWorld) {
                command.titleWaitSeconds = std::chrono::duration<double>(now - command.submitted).count();
                batchWorld = world;
            }
            if (!coveredGameInstance) {
                coveredGameInstance = *ObjectProperty<void*>(world, "OwningGameInstance");
                UpdateCover(log);
            }
            auto* mesh = loadMesh(command.mesh.c_str());
            if (!mesh) throw std::runtime_error("Could not load the portrait's skeletal mesh");
            auto staged = Prepare(gameplay, world, anchor, mesh, command.slot, command.pose, command.clip,
                                  dispatch, loadAsset, log);
            staged->output = command.output;
            staged->framing = command.framing;
            shot = staged.release();
            result = State::Complete;
        }
    } catch (const IncompatiblePose&) {
        log("Native portrait pose was incompatible with the mesh; retrying in the reference pose\r\n");
        result = State::Incompatible;
    } catch (const std::exception& error) {
        log((std::string("Native portrait capture failed: ") + error.what() + "\r\n").c_str());
    }
    if (command.operation == Operation::Render) delete std::exchange(shot, nullptr);
    {
        std::lock_guard lock(mutex);
        state = result;
    }
    changed.notify_all();
}

void FinishBatch(Logger log) {
    for (auto*& shot : shots) delete std::exchange(shot, nullptr);
    batchWorld = nullptr;
    startupTimedOut = false;
    CloseCover(log);
    ReportProgress(0, 0, 0);
}

void* LoadTexture(const wchar_t* filename, std::size_t length, Dispatch dispatch, Logger log) {
    try {
        auto* rendering = DefaultObject("KismetRenderingLibrary");
        auto* world = FindPlayableWorld(DefaultObject("GameplayStatics"), dispatch);
        if (!world) return nullptr;
        const auto count = static_cast<int>(length + 1);
        Call import(rendering, "ImportFileAsTexture2D");
        import.Put("WorldContextObject", world).Put("Filename", String{filename, count, count}).Invoke(dispatch);
        return import.Get<void*>("ReturnValue");
    } catch (const std::exception& error) {
        log((std::string("Native portrait import failed: ") + error.what() + "\r\n").c_str());
        return nullptr;
    }
}

}
