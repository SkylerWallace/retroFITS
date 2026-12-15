#include "MeshCompatibility.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace mesh_compatibility {
namespace {

using Bytes = std::vector<std::uint8_t>;

struct View {
    const std::uint8_t* data;
    std::size_t size;

    bool Has(std::size_t offset, std::size_t count) const {
        return offset <= size && count <= size - offset;
    }

    template<class T>
    T Read(std::size_t offset) const {
        T value{};
        if (Has(offset, sizeof(value))) {
            std::memcpy(&value, data + offset, sizeof(value));
        }
        return value;
    }

    bool SkipArray(std::size_t& offset, std::size_t stride) const {
        if (!Has(offset, 4)) {
            return false;
        }
        const auto count = Read<std::uint32_t>(offset);
        offset += 4;
        if (count > (size - offset) / stride) {
            return false;
        }
        offset += count * stride;
        return true;
    }
};

template<class T>
void Write(Bytes& output, std::size_t offset, T value) {
    std::memcpy(output.data() + offset, &value, sizeof(value));
}

void Append(Bytes& output, View bytes, std::size_t begin, std::size_t end) {
    output.insert(output.end(), bytes.data + begin, bytes.data + end);
}

struct Vector {
    double x, y, z;
};

double Dot(Vector a, Vector b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vector Normalize(Vector v) {
    const double magnitude = std::sqrt(Dot(v, v));
    return magnitude > 1e-9
        ? Vector{v.x / magnitude, v.y / magnitude, v.z / magnitude}
        : Vector{0, 0, 0};
}

std::array<Vector, 2> TangentBasis(Vector normal) {
    const auto [x, y, z] = normal;
    const double sign = z >= 0 ? -1.0 : 1.0;
    const double scale = 1.0 / (z - sign);
    return {Vector{1 + sign * x * x * scale, sign * (x * y * scale), sign * x},
            Vector{x * y * scale, sign + y * y * scale, y}};
}

std::uint32_t Quantize(double component, double range) {
    return static_cast<std::uint32_t>(std::clamp(std::nearbyint(component * range), 0.0, range));
}

// Rebirth's 10:10:10:2 tangent packing, adapted from the MIT-licensed
// FFVII-Rebirth-Mesh-Patcher shader_decode and meshfix implementations.
// See MeshCompatibility.LICENSE.
template<class Component>
std::uint32_t ConvertTangent(View mesh, std::size_t offset) {
    std::array<double, 8> value{};
    for (std::size_t i = 0; i < value.size(); ++i) {
        value[i] = static_cast<double>(mesh.Read<Component>(offset + i * sizeof(Component))) /
                   std::numeric_limits<Component>::max();
    }
    const auto normal = Normalize({value[4], value[5], value[6]});
    const Vector original{value[0], value[1], value[2]};
    const double parallel = Dot(original, normal);
    auto tangent = Vector{original.x - normal.x * parallel, original.y - normal.y * parallel,
                          original.z - normal.z * parallel};
    if (Dot(tangent, tangent) < 1e-12) {
        tangent = TangentBasis(normal)[0];
    }
    tangent = Normalize(tangent);
    const double sum = std::max(std::abs(normal.x) + std::abs(normal.y) + std::abs(normal.z),
                                1e-20);
    const double x = normal.x / sum;
    const double y = normal.y / sum;
    const bool positiveZ = normal.z >= 0;
    const auto packedU = Quantize((x + y + 1) * 0.5, 1023);
    const auto packedV = Quantize((y - x + 1) * 0.5, 1023);
    const double u = packedU / 1023.0;
    const double v = packedV / 1023.0;
    const double dx = u - v;
    const double dy = u + v - 1.0;
    const double dz = (1.0 - std::abs(dx) - std::abs(dy)) * (positiveZ ? 1.0 : -1.0);
    const auto basis = TangentBasis(Normalize({dx, dy, dz}));
    const double cosine = Dot(tangent, basis[0]);
    const double sine = Dot(tangent, basis[1]);
    const double diamond = std::max(std::abs(cosine) + std::abs(sine), 1e-20);
    const auto angle = Quantize(std::abs(cosine) / diamond, 255) |
                       (cosine >= 0 ? 0x100 : 0) | (sine >= 0 ? 0x200 : 0);
    return packedU | (packedV << 10) | (angle << 20) |
           (positiveZ ? 0x40000000U : 0U) | (value[7] >= 0 ? 0x80000000U : 0U);
}

constexpr std::uint8_t kStripDuplicateVertices = 1;

struct Section {
    std::size_t start, duplicates, disabled, end;
    std::uint32_t vertices;
};

struct MeshLayout {
    std::uint32_t lodCount{};
    std::vector<Section> sections;
    std::size_t positions{}, uvEnd{};
    std::size_t tangentHeader{}, tangentEnd{};
    std::uint32_t tangentStride{}, vertexCount{};
};

bool FindLod(View mesh, std::size_t boundsOffset, std::size_t& offset,
             std::uint32_t& lodCount, std::uint32_t& sectionCount, std::uint32_t* boneCount = nullptr) {
    constexpr std::size_t boundSize = 30;
    if (!mesh.Has(boundsOffset, boundSize) || mesh.data[boundsOffset] != 1 ||
        mesh.data[boundsOffset + 1] != 0) {
        return false;
    }
    std::array<float, 7> bounds{};
    std::memcpy(bounds.data(), mesh.data + boundsOffset + 2, sizeof(bounds));
    const double radius = bounds[6];
    if (!std::all_of(bounds.begin(), bounds.end(), [](float value) { return std::isfinite(value); }) ||
        radius < 1e-4 || radius > 100000 || std::abs(bounds[0]) >= 10000 ||
        bounds[3] <= 0 || bounds[4] <= 0 || bounds[5] <= 0 ||
        std::abs(std::hypot(bounds[3], bounds[4], bounds[5]) - radius) > 0.02 * radius) {
        return false;
    }
    offset = boundsOffset + boundSize;
    if (mesh.Read<std::uint32_t>(offset) > 1024 || !mesh.SkipArray(offset, 40)) {
        return false;
    }
    const auto bones = mesh.Read<std::uint32_t>(offset);
    if (!bones || bones > 65535 || !mesh.SkipArray(offset, 12) ||
        mesh.Read<std::uint32_t>(offset) != bones || !mesh.SkipArray(offset, 40) ||
        mesh.Read<std::uint32_t>(offset) != bones || !mesh.SkipArray(offset, 12) ||
        !mesh.Has(offset, 18) || mesh.Read<std::uint32_t>(offset) != 1) {
        return false;
    }
    lodCount = mesh.Read<std::uint32_t>(offset + 4);
    if (boneCount) *boneCount = bones;
    offset += 18;
    if (!lodCount || lodCount > 32 || !mesh.SkipArray(offset, 2) || !mesh.Has(offset, 4)) {
        return false;
    }
    sectionCount = mesh.Read<std::uint32_t>(offset);
    offset += 4;
    return sectionCount && sectionCount <= 1024;
}

bool FindSections(View mesh, std::size_t& offset, std::uint32_t count,
                  std::vector<Section>& sections) {
    sections.clear();
    std::uint64_t baseIndex = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        if (!mesh.Has(offset, 37) || mesh.Read<std::uint16_t>(offset + 2) >= 1024 ||
            mesh.Read<std::uint32_t>(offset + 4) != baseIndex) {
            return false;
        }
        const auto start = offset;
        baseIndex += 3ULL * mesh.Read<std::uint32_t>(offset + 8);
        offset += 33;
        if (!mesh.SkipArray(offset, 2) || !mesh.Has(offset, 30)) {
            return false;
        }
        const auto vertices = mesh.Read<std::uint32_t>(offset);
        offset += 30;
        const auto duplicates = offset;
        if (!(mesh.data[start + 1] & kStripDuplicateVertices) &&
            (!mesh.SkipArray(offset, 4) || !mesh.SkipArray(offset, 8))) {
            return false;
        }
        if (!mesh.Has(offset, 4) || mesh.Read<std::uint32_t>(offset) > 1) {
            return false;
        }
        sections.push_back({start, duplicates, offset, offset + 4, vertices});
        offset += 4;
    }
    return true;
}

bool FindVertexBuffers(View mesh, std::size_t offset, MeshLayout& layout) {
    if (!mesh.SkipArray(offset, 2) || !mesh.Has(offset, 15)) {
        return false;
    }
    offset += 6;
    const auto indexStride = mesh.data[offset++];
    if ((indexStride != 2 && indexStride != 4) ||
        mesh.Read<std::uint32_t>(offset) != indexStride) {
        return false;
    }
    offset += 4;
    if (!mesh.SkipArray(offset, indexStride) || !mesh.Has(offset, 16)) {
        return false;
    }
    const auto positionStride = mesh.Read<std::uint32_t>(offset + 8);
    offset += 12;
    layout.positions = offset + 4;
    if (positionStride != 12 || !mesh.SkipArray(offset, positionStride) ||
        !mesh.Has(offset, 26)) {
        return false;
    }
    offset += 2;
    const auto texCoords = mesh.Read<std::uint32_t>(offset);
    const auto vertices = mesh.Read<std::uint32_t>(offset + 4);
    const auto fullPrecision = mesh.Read<std::uint32_t>(offset + 8);
    const auto highPrecision = mesh.Read<std::uint32_t>(offset + 12);
    const auto tangentHeader = offset + 16;
    const auto tangentStride = mesh.Read<std::uint32_t>(tangentHeader);
    const auto tangentCount = mesh.Read<std::uint32_t>(tangentHeader + 4);
    if (!texCoords || texCoords > 8 || !vertices || tangentCount != vertices ||
        (tangentStride != 4 && tangentStride != 8 && tangentStride != 16) ||
        highPrecision != (tangentStride == 16 ? 1U : 0U) || fullPrecision > 1) {
        return false;
    }
    offset = tangentHeader + 4;
    if (!mesh.SkipArray(offset, tangentStride) || !mesh.Has(offset, 8)) {
        return false;
    }
    const auto tangentEnd = offset;
    const auto uvStride = fullPrecision ? 8U : 4U;
    if (mesh.Read<std::uint32_t>(offset) != uvStride ||
        mesh.Read<std::uint32_t>(offset + 4) != std::uint64_t{vertices} * texCoords) {
        return false;
    }
    offset += 4;
    if (!mesh.SkipArray(offset, uvStride)) {
        return false;
    }
    layout.uvEnd = offset;
    layout.tangentHeader = tangentHeader;
    layout.tangentEnd = tangentEnd;
    layout.tangentStride = tangentStride;
    layout.vertexCount = vertices;
    return true;
}

// Inverse of the packed tangent encoding above, using the signed legacy
// FPackedNormal layout documented by the same mesh patcher.
std::array<std::int8_t, 8> ExpandTangent(std::uint32_t packed) {
    const auto u = (packed & 1023) / 1023.0;
    const auto v = ((packed >> 10) & 1023) / 1023.0;
    const auto x = u - v;
    const auto y = u + v - 1;
    const auto z = (1 - std::abs(x) - std::abs(y)) * (packed & 0x40000000U ? 1 : -1);
    const auto normal = Normalize({x, y, z});
    const auto basis = TangentBasis(normal);
    const auto angle = (packed >> 20) & 1023;
    const auto fraction = (angle & 255) / 255.0;
    const auto c = fraction * (angle & 256 ? 1 : -1);
    const auto s = (1 - fraction) * (angle & 512 ? 1 : -1);
    const auto tangent = Normalize({basis[0].x * c + basis[1].x * s,
                                    basis[0].y * c + basis[1].y * s,
                                    basis[0].z * c + basis[1].z * s});
    const auto component = [](double value) {
        return static_cast<std::int8_t>(std::clamp(std::nearbyint(value * 127), -127.0, 127.0));
    };
    return {component(tangent.x), component(tangent.y), component(tangent.z), 127,
            component(normal.x), component(normal.y), component(normal.z),
            static_cast<std::int8_t>(packed & 0x80000000U ? 127 : -127)};
}

Result ConvertMesh(View mesh, Bytes& output, Target target) {
    MeshLayout layout;
    bool found = false;
    for (std::size_t i = 0; i < std::min<std::size_t>(mesh.size, 65536); ++i) {
        std::size_t offset;
        std::uint32_t sectionCount;
        if (FindLod(mesh, i, offset, layout.lodCount, sectionCount) &&
            FindSections(mesh, offset, sectionCount, layout.sections) &&
            FindVertexBuffers(mesh, offset, layout)) {
            found = true;
            break;
        }
    }
    if (!found) {
        return Result::Unsupported;
    }
    // The matched pre- and post-1.005 author samples keep their UV encoding.
    // A native-format tangent stream therefore passes through byte-for-byte.
    const bool legacy = target == Target::Rebirth104;
    const bool stripped = std::any_of(layout.sections.begin(), layout.sections.end(), [&](const auto& section) {
        return (mesh.data[section.start + 1] & kStripDuplicateVertices) != 0;
    });
    if (legacy ? layout.tangentStride != 4 && !stripped : layout.tangentStride == 4) {
        return Result::Unchanged;
    }
    if (layout.lodCount != 1) {
        return Result::Unsupported;
    }

    if (legacy) {
        std::uint64_t sectionVertices = 0;
        for (const auto& section : layout.sections) {
            sectionVertices += section.vertices;
            if (sectionVertices > layout.vertexCount) return Result::Unsupported;
        }
        Append(output, mesh, 0, layout.sections.front().start);
        for (const auto& section : layout.sections) {
            const auto flags = output.size() + 1;
            Append(output, mesh, section.start, section.disabled);
            if (output[flags] & kStripDuplicateVertices) {
                output[flags] &= ~kStripDuplicateVertices;
                const auto arrays = output.size();
                output.resize(arrays + 12 + std::size_t{section.vertices} * 8, 0);
                Write(output, arrays, std::uint32_t{1});
                Write(output, arrays + 8, section.vertices);
            }
            Append(output, mesh, section.disabled, section.end);
        }
        const bool expand = layout.tangentStride == 4;
        Append(output, mesh, layout.sections.back().end,
               expand ? layout.tangentHeader + 8 : layout.tangentEnd);
        if (expand) {
            Write(output, output.size() - 8, std::uint32_t{8});
            for (std::size_t i = 0; i < layout.vertexCount; ++i) {
                const auto bytes = ExpandTangent(mesh.Read<std::uint32_t>(layout.tangentHeader + 8 + i * 4));
                output.insert(output.end(), bytes.begin(), bytes.end());
            }
        }
        Append(output, mesh, layout.tangentEnd, mesh.size);
        return Result::Converted;
    }

    output.reserve(mesh.size);
    Append(output, mesh, 0, layout.sections.front().start);
    for (const auto& section : layout.sections) {
        const auto stripFlags = output.size() + 1;
        Append(output, mesh, section.start, section.duplicates);
        output[stripFlags] |= kStripDuplicateVertices;
        Append(output, mesh, section.disabled, section.end);
    }
    Append(output, mesh, layout.sections.back().end, layout.tangentHeader + 8);
    Write(output, output.size() - 12, std::uint32_t{0});
    Write(output, output.size() - 8, std::uint32_t{4});
    const auto packedStart = output.size();
    output.resize(packedStart + static_cast<std::size_t>(layout.vertexCount) * 4);
    for (std::size_t i = 0; i < layout.vertexCount; ++i) {
        const auto offset = layout.tangentHeader + 8 + i * layout.tangentStride;
        const auto packed = layout.tangentStride == 16
            ? ConvertTangent<std::int16_t>(mesh, offset)
            : ConvertTangent<std::int8_t>(mesh, offset);
        Write(output, packedStart + i * 4, packed);
    }
    Append(output, mesh, layout.tangentEnd, mesh.size);
    return Result::Converted;
}

} // namespace

SkinWeights WithoutTiara(const Bytes& package, const Bytes& bulk, int accessorySection, float tiaraHeight) {
    const View mesh{package.data(), package.size()};
    MeshLayout layout;
    std::size_t offset{};
    std::uint32_t count{}, skeletonBones{};
    const auto limit = std::min<std::size_t>(mesh.size, 128 * 1024);
    std::size_t start = 0;
    while (start < limit && !FindLod(mesh, start, offset, layout.lodCount, count, &skeletonBones)) ++start;
    if (start == limit || (layout.lodCount != 5 && layout.lodCount != 6) ||
        accessorySection < 0 || !std::isfinite(tiaraHeight)) return {};

    SkinWeights result;
    for (std::uint32_t lod = 0; lod < layout.lodCount; ++lod) {
        // LOD0 uses the original material order. Both Steam cooks move Acc
        // to the first section in every reduced LOD.
        const auto acc = lod ? 0u : static_cast<unsigned>(accessorySection);
        if (count > 32 || acc >= count || !FindSections(mesh, offset, count, layout.sections)) return {};
        std::size_t vertices = 0;
        for (const auto& section : layout.sections) vertices += section.vertices;
        if (!vertices || vertices > 250000) return {};

        View data = mesh;
        std::size_t positions{}, weights{}, stride{};
        if (lod + 1 < layout.lodCount) {
            // Streamed LODs keep the position and weight buffer spans in
            // the export and their contents in the mesh's bulk chunk.
            constexpr std::size_t streamHeader = 185;
            if (!mesh.SkipArray(offset, 2) || !mesh.Has(offset, streamHeader) ||
                mesh.Read<std::uint32_t>(offset + 49) != vertices) return {};
            const View stream{bulk.data(), bulk.size()};
            const auto base = mesh.Read<std::uint64_t>(offset + 16);
            const auto size = mesh.Read<std::uint32_t>(offset + 12);
            if (!stream.Has(base, size)) return {};
            data = {stream.data + base, size};
            positions = mesh.Read<std::uint32_t>(offset + 89);
            weights = mesh.Read<std::uint32_t>(offset + 121);
            stride = 2ull * mesh.Read<std::uint32_t>(offset + 65);
            if (mesh.Read<std::uint32_t>(offset + 93) != vertices * 12 ||
                mesh.Read<std::uint32_t>(offset + 125) != vertices * stride) return {};
            offset += streamHeader;
        } else {
            // Only the lowest detail level stores the buffers inline.
            if (!FindVertexBuffers(mesh, offset, layout) || layout.vertexCount != vertices ||
                !mesh.Has(layout.uvEnd, 30)) return {};
            positions = layout.positions;
            weights = layout.uvEnd + 30;
            stride = 2ull * mesh.Read<std::uint32_t>(layout.uvEnd + 6);
            if (mesh.Read<std::uint32_t>(layout.uvEnd + 26) != vertices * stride) return {};
        }
        if ((stride != 8 && stride != 16) || !data.Has(positions, vertices * 12) ||
            !data.Has(weights, vertices * stride)) return {};

        // SetSkinWeightOverride consumes skeleton indices for the entire LOD.
        // Preserve every non-tiara weight and collapse only the isolated
        // headpiece to a point. Hiding the entire slot also removes jewelry.
        auto& output = result.emplace_back(vertices);
        std::size_t vertex = 0, hidden = 0;
        for (std::size_t s = 0; s < count; ++s) {
            const auto& section = layout.sections[s];
            const auto boneCount = mesh.Read<std::uint32_t>(section.start + 33);
            for (std::size_t i = 0; i < section.vertices; ++i, ++vertex) {
                const auto* input = data.data + weights + vertex * stride;
                const auto* influence = input + stride / 2;
                auto& target = output[vertex];
                unsigned total = 0;
                for (std::size_t j = 0; j < stride / 2; ++j) {
                    if (!influence[j]) continue;
                    if (input[j] >= boneCount) return {};
                    target.bones[j] = mesh.Read<std::uint16_t>(section.start + 37 + 2 * input[j]);
                    if (target.bones[j] >= skeletonBones) return {};
                    target.weights[j] = influence[j];
                    total += influence[j];
                }
                if (total != 255) return {};
                if (s == acc && data.Read<float>(positions + vertex * 12 + 8) > tiaraHeight) {
                    if (target.bones[0] != 7 || target.weights[0] != 255) return {}; // C_Head_a
                    target = {};
                    ++hidden;
                }
            }
        }
        if (!hidden || hidden >= layout.sections[acc].vertices || (!lod && hidden != 3351)) return {};
        if (lod + 1 < layout.lodCount) {
            offset += 10; // Next LOD's strip flags and two serialized booleans.
            if (!mesh.SkipArray(offset, 2) || !mesh.Has(offset, 4)) return {};
            count = mesh.Read<std::uint32_t>(offset);
            offset += 4;
        }
    }
    return result;
}

Result ConvertPackage(const Bytes& input, Bytes& converted, Target target) {
    constexpr std::uint64_t skeletalMeshClass = 0x42d93e6acfce1861;
    constexpr std::size_t exportEntrySize = 72;
    const View package{input.data(), input.size()};
    if (!package.Has(0, 64)) {
        return Result::Unsupported;
    }
    const auto exports = package.Read<std::uint32_t>(44);
    const auto bundles = package.Read<std::uint32_t>(48);
    const auto graph = package.Read<std::uint32_t>(52);
    const auto graphSize = package.Read<std::uint32_t>(56);
    if (exports < 64 || bundles < exports || graph < bundles ||
        (bundles - exports) % exportEntrySize || !package.Has(graph, graphSize)) {
        return Result::Unsupported;
    }
    const std::size_t payloadStart = static_cast<std::size_t>(graph) + graphSize;
    std::size_t cursor = payloadStart;
    Bytes patched;
    for (std::size_t entry = exports; entry < bundles; entry += exportEntrySize) {
        const auto length = package.Read<std::uint64_t>(entry + 8);
        const auto type = package.Read<std::uint64_t>(entry + 32);
        if (length > package.size - cursor) {
            return Result::Unsupported;
        }
        const auto end = cursor + static_cast<std::size_t>(length);
        Bytes replacement;
        if (type == skeletalMeshClass) {
            const auto result = ConvertMesh({package.data + cursor, end - cursor}, replacement, target);
            if (result == Result::Unsupported) {
                return result;
            }
            if (result == Result::Converted) {
                if (patched.empty()) {
                    patched.reserve(package.size);
                    Append(patched, package, 0, cursor);
                }
            }
        }
        if (!patched.empty()) {
            const auto originalOffset = package.Read<std::uint64_t>(entry);
            const auto removed = cursor > patched.size() ? cursor - patched.size() : 0;
            const auto added = patched.size() > cursor ? patched.size() - cursor : 0;
            if (originalOffset < removed || originalOffset > std::numeric_limits<std::uint64_t>::max() - added) {
                return Result::Unsupported;
            }
            Write(patched, entry, originalOffset - removed + added);
            if (replacement.empty()) {
                Append(patched, package, cursor, end);
            } else {
                Write(patched, entry + 8, static_cast<std::uint64_t>(replacement.size()));
                patched.insert(patched.end(), replacement.begin(), replacement.end());
            }
        }
        cursor = end;
    }
    if (patched.empty()) {
        return Result::Unchanged;
    }
    Append(patched, package, cursor, package.size);
    converted = std::move(patched);
    return Result::Converted;
}

} // namespace mesh_compatibility
