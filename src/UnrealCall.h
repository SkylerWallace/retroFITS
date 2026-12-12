#pragma once

#include "third_party/rebirth_addr/rebirth_addr.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>

namespace unreal {

template<class T>
T Read(const void* object, std::size_t offset) {
    T value;
    std::memcpy(&value, static_cast<const std::byte*>(object) + offset, sizeof(value));
    return value;
}

inline bool Named(const void* object, std::size_t offset, const char* expected) {
    char name[128];
    return rebirth_addr::live_name(Read<std::uint32_t>(object, offset),
                                   Read<std::uint32_t>(object, offset + 4), name, sizeof(name)) &&
           _stricmp(name, expected) == 0;
}

// UE4.26 reflection layout, shared by the supported builds. Look up properties
// and parameters by name and check their reflected size before copying values.
inline void* Property(void* type, const char* name, bool inherited) {
    for (int depth = 0; type && depth < 32; ++depth) {
        auto* field = Read<void*>(type, 0x50);
        for (int i = 0; field && i < 4096; ++i, field = Read<void*>(field, 0x20)) {
            if (Named(field, 0x28, name)) return field;
        }
        type = inherited ? Read<void*>(type, 0x40) : nullptr;
    }
    return nullptr;
}

inline void* Function(void* object, const char* name) {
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

inline int Offset(void* field, std::size_t expectedSize) {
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

    void Invoke(void (*dispatch)(void*, void*, void*)) { dispatch(object_, function_, params_.data()); }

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

}
