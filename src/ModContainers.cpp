#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>

#include "ModContainers.h"
#include "MeshCompatibility.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>

namespace mod_containers {
namespace {

using Path = std::filesystem::path;
constexpr std::uint64_t kMax40Bit = (1ULL << 40) - 1;
constexpr std::size_t kTocHeader = 144;
constexpr std::size_t kBlockEntry = 12;
constexpr std::size_t kChunkId = 12;
constexpr std::size_t kChunkSpan = 10;
constexpr std::size_t kChunkMeta = 33;
constexpr std::uint8_t kExportBundle = 2;
constexpr std::uint8_t kContainerHeader = 10;

void Require(bool valid, const char* message) {
    if (!valid) {
        throw std::runtime_error(message);
    }
}

std::uint64_t Read(const Bytes& bytes, std::size_t offset, std::size_t size, bool big = false) {
    Require(offset <= bytes.size() && size <= bytes.size() - offset, "Truncated IoStore table");
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < size; ++i) {
        value = (value << 8) | bytes[offset + (big ? i : size - i - 1)];
    }
    return value;
}

void Write(Bytes& bytes, std::size_t offset, std::size_t size,
           std::uint64_t value, bool big = false) {
    for (std::size_t i = 0; i < size; ++i) {
        bytes[offset + (big ? size - i - 1 : i)] = static_cast<std::uint8_t>(value >> (8 * i));
    }
}

void Write(std::ofstream& out, const std::uint8_t* data, std::size_t size) {
    if (size) {
        out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
        Require(static_cast<bool>(out), "Could not write converted IoStore file");
    }
}

Bytes ReadAt(std::ifstream& file, std::uint64_t offset, std::size_t count) {
    Bytes result(count);
    if (count) {
        file.seekg(static_cast<std::streamoff>(offset));
        file.read(reinterpret_cast<char*>(result.data()), static_cast<std::streamsize>(count));
        Require(static_cast<bool>(file), "Truncated IoStore file");
    }
    return result;
}

struct Chunk {
    std::uint64_t id, offset, length;
    std::uint8_t type;
};

struct Block {
    std::uint64_t offset;
    std::size_t compressedSize, rawSize;
    std::uint8_t method;
};

struct Container {
    Bytes toc;
    std::ifstream data;
    std::uint64_t dataSize;
    std::size_t chunkCount, blockCount, blockSize, spanTable, blockTable, methods,
                metaTable;
    std::vector<std::string> codecs;

    explicit Container(const Path& path) {
        const auto size = std::filesystem::file_size(path);
        Require(size >= kTocHeader && size < 128 * 1024 * 1024, "Invalid IoStore TOC size");
        std::ifstream input(path, std::ios::binary);
        toc = ReadAt(input, 0, static_cast<std::size_t>(size));
        const bool singlePartition = toc[16] == 2 ||
            (toc[16] == 3 && Read(toc, 52, 4) == 1);
        Require(!std::memcmp(toc.data(), "-==--==--==--==-", 16) && singlePartition &&
                Read(toc, 20, 4) == kTocHeader && Read(toc, 32, 4) == kBlockEntry &&
                !(toc[0x50] & ~0x09),
                "Expected an unsigned, unencrypted single-partition UE4 IoStore mod");
        chunkCount = static_cast<std::size_t>(Read(toc, 24, 4));
        blockCount = static_cast<std::size_t>(Read(toc, 28, 4));
        const auto methodCount = static_cast<std::size_t>(Read(toc, 36, 4));
        const auto methodLength = static_cast<std::size_t>(Read(toc, 40, 4));
        blockSize = static_cast<std::size_t>(Read(toc, 44, 4));
        const auto directorySize = static_cast<std::size_t>(Read(toc, 48, 4));
        Require(chunkCount && blockCount && blockSize && blockSize <= 0xffffff &&
                methodCount < 256 && methodLength <= 255 && (!methodCount || methodLength),
                "Invalid IoStore table dimensions");
        spanTable = kTocHeader + chunkCount * kChunkId;
        blockTable = spanTable + chunkCount * kChunkSpan;
        methods = blockTable + blockCount * kBlockEntry;
        metaTable = methods + methodCount * methodLength + directorySize;
        Require(metaTable + chunkCount * kChunkMeta == toc.size(), "Unknown IoStore TOC layout");
        codecs.emplace_back();
        for (std::size_t i = 0; i < methodCount; ++i) {
            const auto* start = reinterpret_cast<const char*>(toc.data() + methods + i * methodLength);
            codecs.emplace_back(start, std::find(start, start + methodLength, '\0'));
            for (auto& c : codecs.back()) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
        }
        auto dataPath = path;
        dataPath.replace_extension(L".ucas");
        data.open(dataPath, std::ios::binary);
        Require(static_cast<bool>(data), "Missing IoStore UCAS");
        dataSize = std::filesystem::file_size(dataPath);
    }

    Chunk GetChunk(std::size_t index) const {
        const auto id = kTocHeader + index * kChunkId;
        const auto span = spanTable + index * kChunkSpan;
        const Chunk chunk{Read(toc, id, 8), Read(toc, span, 5, true),
                          Read(toc, span + 5, 5, true), toc[id + 11]};
        Require(chunk.offset % blockSize == 0 && chunk.offset / blockSize <= blockCount &&
                (chunk.length + blockSize - 1) / blockSize <= blockCount - chunk.offset / blockSize,
                "Invalid IoStore chunk span");
        return chunk;
    }

    Block GetBlock(std::size_t index) const {
        Require(index < blockCount, "Bad IoStore block index");
        const auto offset = blockTable + index * kBlockEntry;
        const Block block{Read(toc, offset, 5), static_cast<std::size_t>(Read(toc, offset + 5, 3)),
                          static_cast<std::size_t>(Read(toc, offset + 8, 3)), toc[offset + 11]};
        Require(block.rawSize > 0 && block.rawSize <= blockSize &&
                block.method < codecs.size() && (block.method || block.rawSize == block.compressedSize) &&
                block.offset <= dataSize && block.compressedSize && block.compressedSize <= dataSize - block.offset,
                "Invalid IoStore block");
        return block;
    }

    Bytes ReadChunk(Chunk chunk, Decompress decode, std::size_t limit) {
        const auto wanted = static_cast<std::size_t>(std::min<std::uint64_t>(chunk.length, limit));
        std::size_t index = static_cast<std::size_t>(chunk.offset / blockSize);
        Bytes result;
        result.reserve(wanted);
        while (result.size() < wanted) {
            const auto block = GetBlock(index++);
            auto raw = ReadAt(data, block.offset, block.compressedSize);
            if (block.method) {
                Bytes decoded(block.rawSize);
                Require(decode && decode(codecs[block.method], raw, decoded) &&
                        decoded.size() == block.rawSize, "Unable to decompress a mod chunk");
                raw = std::move(decoded);
            }
            const auto count = std::min(raw.size(), wanted - result.size());
            result.insert(result.end(), raw.begin(), raw.begin() + count);
        }
        return result;
    }
};

constexpr std::uint64_t kSkeletalMesh = 0x42d93e6acfce1861;
constexpr std::uint64_t kCharacterRegistration = 0xbc84a4240bbde881;

bool HasExportClass(const Bytes& inspection, std::uint64_t wanted) {
    const auto start = Read(inspection, 44, 4);
    const auto end = Read(inspection, 48, 4);
    for (auto i = start; i < end; i += 72) {
        if (Read(inspection, static_cast<std::size_t>(i + 32), 8) == wanted) {
            return true;
        }
    }
    return false;
}

void UpdatePackageLengths(Bytes& header, const std::map<std::uint64_t, std::int64_t>& changes) {
    const auto count = Read(header, 32, 4);
    const auto start = static_cast<std::size_t>(36 + count * 8 + 4);
    Require(start <= header.size() && count <= (header.size() - start) / 32,
            "Bad IoStore package header");
    std::size_t updated = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const auto entry = changes.find(Read(header, 36 + i * 8, 8));
        if (entry != changes.end()) {
            const auto offset = start + i * 32;
            const auto size = Read(header, offset, 8);
            const auto delta = entry->second;
            const auto magnitude = static_cast<std::uint64_t>(delta < 0 ? -delta : delta);
            Require(delta < 0 ? size >= magnitude : size <= UINT64_MAX - magnitude,
                    "Invalid mesh package length");
            Write(header, offset, 8, delta < 0 ? size - magnitude : size + magnitude);
            ++updated;
        }
    }
    Require(updated == changes.size(), "Mesh package is missing from the container header");
}

void WriteCopy(Container& source, const Path& input, const Path& output,
               const std::map<std::size_t, Bytes>& modified,
               const Bytes* headerAndIds = nullptr, const Bytes* directory = nullptr,
               const Bytes* pak = nullptr) {
    Require(std::filesystem::create_directory(output), "Converted mod directory already exists");
    try {
        auto casPath = output / input.filename();
        casPath.replace_extension(L".ucas");
        auto pakPath = input;
        pakPath.replace_extension(L".pak");
        if (pak) {
            std::ofstream stub(output / pakPath.filename(), std::ios::binary);
            Write(stub, pak->data(), pak->size());
        } else {
            std::filesystem::copy_file(pakPath, output / pakPath.filename());
        }
        std::ofstream cas(casPath, std::ios::binary);
        Bytes index(source.toc.begin(), source.toc.begin() + source.blockTable);
        if (headerAndIds) {
            std::copy(headerAndIds->begin(), headerAndIds->end(), index.begin());
        }
        Bytes meta(source.toc.begin() + source.metaTable, source.toc.end());
        BCRYPT_ALG_HANDLE sha{};
        Require(BCryptOpenAlgorithmProvider(&sha, BCRYPT_SHA1_ALGORITHM, nullptr, 0) >= 0,
                "Unable to initialize IoStore chunk hashing");
        struct CloseHash {
            BCRYPT_ALG_HANDLE handle;
            ~CloseHash() { BCryptCloseAlgorithmProvider(handle, 0); }
        } release{sha};
        std::uint64_t physical = 0;
        std::size_t blocks = 0;
        auto addBlock = [&](const Bytes& bytes, std::size_t offset, std::size_t count,
                            std::size_t size, std::uint8_t method) {
            const auto padding = (16 - physical % 16) % 16;
            const std::array<std::uint8_t, 16> zero{};
            Write(cas, zero.data(), static_cast<std::size_t>(padding));
            physical += padding;
            const auto entry = index.size();
            index.resize(entry + kBlockEntry);
            Require(physical <= kMax40Bit && count <= 0xffffff, "Converted IoStore exceeds format limits");
            Write(index, entry, 5, physical);
            Write(index, entry + 5, 3, count);
            Write(index, entry + 8, 3, size);
            index[entry + 11] = method;
            Write(cas, bytes.data() + offset, count);
            physical += count;
            ++blocks;
        };

        for (std::size_t i = 0; i < source.chunkCount; ++i) {
            const auto chunk = source.GetChunk(i);
            const auto replacement = modified.find(i);
            const auto span = source.spanTable + i * kChunkSpan;
            Require(blocks <= kMax40Bit / source.blockSize, "Converted IoStore exceeds virtual offsets");
            Write(index, span, 5, blocks * source.blockSize, true);
            if (replacement == modified.end()) {
                for (std::size_t j = 0; j < (chunk.length + source.blockSize - 1) / source.blockSize; ++j) {
                    const auto block = source.GetBlock(static_cast<std::size_t>(chunk.offset / source.blockSize) + j);
                    const auto bytes = ReadAt(source.data, block.offset, block.compressedSize);
                    addBlock(bytes, 0, bytes.size(), block.rawSize, block.method);
                }
                continue;
            }
            auto& bytes = replacement->second;
            Write(index, span + 5, 5, bytes.size(), true);
            for (std::size_t j = 0; j < bytes.size(); j += source.blockSize) {
                const auto size = std::min(source.blockSize, bytes.size() - j);
                addBlock(bytes, j, size, size, 0);
            }
            const auto hash = meta.data() + i * kChunkMeta;
            Require(bytes.size() <= std::numeric_limits<ULONG>::max() &&
                    BCryptHash(sha, nullptr, 0, const_cast<std::uint8_t*>(bytes.data()),
                               static_cast<ULONG>(bytes.size()), hash, 20) >= 0,
                    "Unable to hash a converted mod chunk");
        }
        Require(blocks <= std::numeric_limits<std::uint32_t>::max(), "Too many IoStore blocks");
        Write(index, 28, 4, blocks);
        std::ofstream toc(output / input.filename(), std::ios::binary);
        Write(toc, index.data(), index.size());
        const auto oldDirectorySize = static_cast<std::size_t>(Read(source.toc, 48, 4));
        const auto oldDirectory = source.metaTable - oldDirectorySize;
        Write(toc, source.toc.data() + source.methods,
              (directory ? oldDirectory : source.metaTable) - source.methods);
        if (directory) {
            Write(toc, directory->data(), directory->size());
        }
        Write(toc, meta.data(), meta.size());
        cas.close();
        toc.close();
        Require(static_cast<bool>(cas) && static_cast<bool>(toc), "Could not close converted mod files");
    } catch (...) {
        // Only remove the three known files in the directory created above.
        for (const auto* extension : {L".pak", L".ucas", L".utoc"}) {
            auto file = output / input.filename();
            file.replace_extension(extension);
            std::error_code ignored;
            std::filesystem::remove(file, ignored);
        }
        std::error_code ignored;
        std::filesystem::remove(output, ignored);
        throw;
    }
}

using Digest = std::array<std::uint8_t, 32>;

Digest HashFile(const Path& path) {
    std::ifstream file(path, std::ios::binary);
    Require(static_cast<bool>(file), "Could not open stock FIT source");
    struct Hash {
        BCRYPT_ALG_HANDLE algorithm{};
        BCRYPT_HASH_HANDLE handle{};
        ~Hash() {
            if (handle) BCryptDestroyHash(handle);
            if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
        }
    } hash;
    Require(BCryptOpenAlgorithmProvider(&hash.algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 &&
            BCryptCreateHash(hash.algorithm, &hash.handle, nullptr, 0, nullptr, 0, 0) >= 0,
            "Could not initialize stock FIT hashing");
    Bytes buffer(1024 * 1024);
    while (file.read(reinterpret_cast<char*>(buffer.data()), buffer.size()) || file.gcount()) {
        Require(BCryptHashData(hash.handle, buffer.data(), static_cast<ULONG>(file.gcount()), 0) >= 0,
                "Could not hash stock FIT source");
    }
    Digest result{};
    Require(file.eof() && !file.bad() &&
            BCryptFinishHash(hash.handle, result.data(), static_cast<ULONG>(result.size()), 0) >= 0,
            "Could not finish stock FIT source hash");
    return result;
}

struct BoneList {
    std::size_t offset{}, count{};
};

struct RigRepair {
    std::uint64_t package{};
    std::size_t size{};
    Digest digest{};
    std::size_t boneInfo{}, bindPose{}, nameMap{};
    BoneList required, active;
    std::vector<BoneList> sections;
    std::vector<std::uint16_t> boneIndices;
};

std::vector<RigRepair> ReadRigRepairs(std::string_view recipe) {
    if (recipe.empty()) return {};
    std::istringstream input{std::string(recipe)};
    std::string format;
    std::size_t recordCount{};
    constexpr auto invalid = "Invalid weapon rig recipe";
    Require(static_cast<bool>(input >> format >> recordCount) && format == "RFRIG1" &&
            recordCount > 0 && recordCount <= 256, invalid);
    std::vector<RigRepair> repairs(recordCount);
    for (auto& repair : repairs) {
        std::string digest;
        std::size_t boneCount{}, sectionCount{};
        Require(static_cast<bool>(input >> std::hex >> repair.package >> std::dec >> repair.size >> digest >>
                boneCount >> repair.boneInfo >> repair.bindPose >> repair.nameMap >>
                repair.required.offset >> repair.required.count >> repair.active.offset >> repair.active.count >>
                sectionCount) && digest.size() == repair.digest.size() * 2 && boneCount > 0 &&
                boneCount <= 65535 && sectionCount > 0 && sectionCount <= 1024, invalid);
        for (std::size_t i = 0; i < repair.digest.size(); ++i) {
            const auto* hex = digest.data() + i * 2;
            const auto parsed = std::from_chars(hex, hex + 2, repair.digest[i], 16);
            Require(parsed.ec == std::errc{} && parsed.ptr == hex + 2, invalid);
        }
        repair.sections.resize(sectionCount);
        for (auto& list : repair.sections) {
            Require(static_cast<bool>(input >> list.offset >> list.count), invalid);
        }
        repair.boneIndices.resize(boneCount);
        std::vector<bool> used(boneCount);
        for (auto& index : repair.boneIndices) {
            Require(static_cast<bool>(input >> index) && index < boneCount && !used[index], invalid);
            used[index] = true;
        }
    }
    Require((input >> std::ws).eof(), invalid);
    return repairs;
}

bool ApplyRigRepair(const RigRepair& repair, Bytes& data) {
    if (repair.size != data.size()) return false;
    Digest actual{};
    Require(BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, data.data(), static_cast<ULONG>(data.size()),
                       actual.data(), static_cast<ULONG>(actual.size())) >= 0,
            "Could not verify the weapon rig recipe input");
    if (actual != repair.digest) return false;

    const auto& newIndex = repair.boneIndices;
    const auto boneCount = newIndex.size();
    const auto checkList = [&](BoneList list, std::size_t stride) {
        Require(list.offset >= 4 && list.offset <= data.size() &&
                list.count <= (data.size() - list.offset) / stride &&
                Read(data, list.offset - 4, 4) == list.count, "Weapon rig recipe layout mismatch");
    };
    checkList({repair.boneInfo, boneCount}, 12);
    checkList({repair.bindPose, boneCount}, 40);
    checkList({repair.nameMap, boneCount}, 12);
    checkList(repair.required, 2);
    checkList(repair.active, 2);
    for (const auto section : repair.sections) checkList(section, 2);

    // Copy the original bind transforms. Preserve each section's local slot
    // order so the vertex weights continue to refer to the same joints.
    const auto original = data;
    for (std::size_t old = 0; old < boneCount; ++old) {
        const auto next = newIndex[old];
        const auto oldInfo = repair.boneInfo + old * 12;
        const auto newInfo = repair.boneInfo + next * 12;
        const auto parent = Read(original, oldInfo + 8, 4);
        Require((old == 0 && next == 0 && parent == 0xffffffffu) ||
                (old != 0 && parent < old && newIndex[parent] < next), "Invalid remapped bone hierarchy");
        Write(data, newInfo, 8, Read(original, oldInfo, 8));
        Write(data, newInfo + 8, 4, parent == 0xffffffffu ? parent : newIndex.at(parent));
        std::copy_n(original.data() + repair.bindPose + old * 40, 40,
                    data.data() + repair.bindPose + next * 40);
        const auto nameIndex = repair.nameMap + old * 12 + 8;
        Write(data, nameIndex, 4, newIndex.at(Read(original, nameIndex, 4)));
    }

    auto remapList = [&](BoneList list, bool sort) {
        std::vector<std::uint16_t> indices(list.count);
        for (std::size_t i = 0; i < list.count; ++i) {
            indices[i] = newIndex.at(Read(original, list.offset + i * 2, 2));
        }
        if (sort) std::sort(indices.begin(), indices.end());
        for (std::size_t i = 0; i < list.count; ++i) {
            Write(data, list.offset + i * 2, 2, indices[i]);
        }
    };
    remapList(repair.required, true);
    remapList(repair.active, true);
    for (const auto section : repair.sections) remapList(section, false);
    return true;
}

} // namespace

Sha256Digest Sha256(const Path& path) {
    return HashFile(path);
}

void PrepareStockFit(const Path& tocPath, const Path& recipe, const Path& output, Decompress decode) {
    const auto size = std::filesystem::file_size(recipe);
    Require(size >= 72 && size <= 16 * 1024 * 1024, "Invalid stock FIT recipe size");
    std::ifstream stream(recipe, std::ios::binary);
    const auto bytes = ReadAt(stream, 0, static_cast<std::size_t>(size));
    Require(!std::memcmp(bytes.data(), "RFSTOCK1", 8), "Unknown stock FIT recipe");
    auto casPath = tocPath;
    casPath.replace_extension(L".ucas");
    const auto tocHash = HashFile(tocPath);
    const auto casHash = HashFile(casPath);
    Require(std::equal(tocHash.begin(), tocHash.end(), bytes.begin() + 8) &&
            std::equal(casHash.begin(), casHash.end(), bytes.begin() + 40),
            "Stock FIT source does not match the version pinned by the Collection");
    Container source(tocPath);
    std::size_t pos = 72;
    auto integer = [&] {
        const auto value = static_cast<std::size_t>(Read(bytes, pos, 4));
        pos += 4;
        return value;
    };
    auto blob = [&](std::size_t length) {
        Require(pos <= bytes.size() && length <= bytes.size() - pos, "Truncated stock FIT recipe");
        Bytes result(bytes.begin() + pos, bytes.begin() + pos + length);
        pos += length;
        return result;
    };
    auto header = blob(source.spanTable);
    Require(std::equal(header.begin(), header.begin() + 28, source.toc.begin()) &&
            Read(header, 36, 4) == Read(source.toc, 36, 4) &&
            Read(header, 40, 4) == Read(source.toc, 40, 4) &&
            Read(header, 44, 4) == source.blockSize, "Incompatible stock FIT recipe header");
    auto directory = blob(Read(header, 48, 4));
    auto pak = blob(integer());
    Require(!pak.empty() && pak.size() <= 4096, "Invalid stock FIT mount stub");
    const auto count = integer();
    Require(count <= source.chunkCount, "Too many stock FIT recipe edits");
    std::map<std::size_t, Bytes> modified;
    for (std::size_t i = 0; i < count; ++i) {
        const auto index = integer();
        const auto prefix = integer();
        auto replacement = blob(integer());
        Require(index < source.chunkCount && !modified.count(index), "Invalid stock FIT edit index");
        const auto chunk = source.GetChunk(index);
        Require(prefix <= chunk.length && chunk.length <= 256 * 1024 * 1024 &&
                (chunk.type == kExportBundle || chunk.type == kContainerHeader),
                "Invalid stock FIT package header edit");
        if (chunk.type == kContainerHeader) {
            Require(prefix == chunk.length, "Incomplete stock FIT package store header");
        } else {
            auto original = source.ReadChunk(chunk, decode, static_cast<std::size_t>(chunk.length));
            Require(prefix == Read(original, 52, 4) + Read(original, 56, 4) &&
                    replacement.size() == Read(replacement, 52, 4) + Read(replacement, 56, 4),
                    "Stock FIT recipe must replace only package metadata");
            replacement.insert(replacement.end(), original.begin() + prefix, original.end());
        }
        modified.emplace(index, std::move(replacement));
    }
    Require(pos == bytes.size(), "Unexpected trailing stock FIT data");
    WriteCopy(source, tocPath, output, modified, &header, &directory, &pak);
}

Report Prepare(const Path& tocPath, const Path& outputDirectory, Decompress decode,
               mesh_compatibility::Target target, std::string_view rigRecipe) {
    Container source(tocPath);
    const auto repairs = ReadRigRepairs(rigRecipe);
    Report report;
    std::map<std::size_t, Bytes> modified;
    std::map<std::uint64_t, std::int64_t> changes;
    std::size_t headerIndex = source.chunkCount;
    constexpr std::size_t maxAsset = 256 * 1024 * 1024;
    for (std::size_t i = 0; i < source.chunkCount; ++i) {
        const auto chunk = source.GetChunk(i);
        if (chunk.type == kContainerHeader) {
            headerIndex = i;
        }
        if (chunk.type != kExportBundle || chunk.length < 64) {
            continue;
        }
        auto inspection = source.ReadChunk(chunk, decode, 64);
        const auto start = Read(inspection, 44, 4);
        const auto end = Read(inspection, 48, 4);
        Require(start >= 64 && end >= start && end <= chunk.length &&
                end <= 8 * 1024 * 1024 && (end - start) % 72 == 0, "Invalid Zen package exports");
        inspection = source.ReadChunk(chunk, decode, static_cast<std::size_t>(end));
        const bool mesh = HasExportClass(inspection, kSkeletalMesh);
        const bool registration = HasExportClass(inspection, kCharacterRegistration);
        const auto hasName = [&](std::string_view name) {
            return std::search(inspection.begin(), inspection.end(), name.begin(), name.end()) != inspection.end();
        };
        if (chunk.length <= 2 * 1024 * 1024 &&
            (hasName("ModConfiguration") || hasName("SlotToggles") || hasName("ColorMaterials"))) {
            report.wardrobePackages.push_back(source.ReadChunk(chunk, decode, 2 * 1024 * 1024));
        }
        if (!mesh && !registration) {
            continue;
        }
        Require(chunk.length <= maxAsset, "Mod asset exceeds the supported size");
        auto data = source.ReadChunk(chunk, decode, maxAsset);
        if (registration) {
            report.characterRegistrations.push_back(std::move(data));
            continue;
        }
        const auto originalSize = data.size();
        const bool repaired = std::any_of(repairs.begin(), repairs.end(), [&](const RigRepair& repair) {
            return repair.package == chunk.id && ApplyRigRepair(repair, data);
        });
        Bytes converted;
        const auto result = mesh_compatibility::ConvertPackage(data, converted, target);
        Require(result != mesh_compatibility::Result::Unsupported, "Unsupported skeletal mesh layout");
        if (result == mesh_compatibility::Result::Converted || repaired) {
            if (result == mesh_compatibility::Result::Unchanged) converted = std::move(data);
            changes.emplace(chunk.id, static_cast<std::int64_t>(converted.size()) -
                                      static_cast<std::int64_t>(originalSize));
            modified.emplace(i, std::move(converted));
            ++report.convertedMeshes;
        }
    }
    if (!modified.empty()) {
        Require(headerIndex < source.chunkCount, "Mod container has no package header");
        auto header = source.ReadChunk(source.GetChunk(headerIndex), decode, maxAsset);
        UpdatePackageLengths(header, changes);
        modified.emplace(headerIndex, std::move(header));
        WriteCopy(source, tocPath, outputDirectory, modified);
    }
    return report;
}

} // namespace mod_containers
