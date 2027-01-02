#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>

#include "ModContainers.h"
#include "Startup.h"
#include <optional>
#include "WeaponAppearances.h"
#include "PlayerRoster.h"
#include "MeshCompatibility.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstring>
#include <fstream>
#include <future>
#include <thread>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

extern "C" std::uint64_t retrofits_cityhash64(const std::uint8_t*, std::size_t);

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

void CheckSha1(Bytes& bytes, const std::uint8_t* expected, const char* message) {
    std::array<std::uint8_t, 20> hash{};
    Require(bytes.size() <= std::numeric_limits<ULONG>::max() &&
            BCryptHash(BCRYPT_SHA1_ALG_HANDLE, nullptr, 0, bytes.data(), static_cast<ULONG>(bytes.size()),
                       hash.data(), static_cast<ULONG>(hash.size())) >= 0 &&
            std::equal(hash.begin(), hash.end(), expected), message);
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
        dataPath.replace_extension(path.extension() == L".rfutoc" ? L".rfucas" : L".ucas");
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

    void CheckChunkHash(std::size_t index, Bytes& bytes) const {
        // WriteCopy stores SHA-1 for rewritten chunks. Some original packs
        // omit the digest for untouched chunks.
        const auto hash = toc.data() + metaTable + index * kChunkMeta;
        if (std::any_of(hash, hash + 20, [](auto b) { return b != 0; })) {
            CheckSha1(bytes, hash, "Cached IoStore chunk hash mismatch");
        }
    }

    // Export inspection asks for a short prefix, then the table and sometimes
    // the full asset. Keep one decoded prefix block local to this container.
    std::size_t prefixIndex = SIZE_MAX;
    Bytes prefix;

    Bytes ReadChunk(Chunk chunk, Decompress decode, std::size_t limit) {
        const auto wanted = static_cast<std::size_t>(std::min<std::uint64_t>(chunk.length, limit));
        std::size_t index = static_cast<std::size_t>(chunk.offset / blockSize);
        Bytes result;
        result.reserve(wanted);
        while (result.size() < wanted) {
            const auto current = index++;
            const auto block = GetBlock(current);
            Require(block.rawSize >= std::min(blockSize, wanted - result.size()),
                    "Incomplete IoStore chunk block");
            if (current == prefixIndex) {
                const auto count = std::min(prefix.size(), wanted - result.size());
                result.insert(result.end(), prefix.begin(), prefix.begin() + count);
                continue;
            }
            auto raw = ReadAt(data, block.offset, block.compressedSize);
            if (block.method) {
                Bytes decoded(block.rawSize);
                Require(decode && decode(codecs[block.method], raw, decoded) &&
                        decoded.size() == block.rawSize, "Unable to decompress a mod chunk");
                raw = std::move(decoded);
            }
            const auto count = std::min(raw.size(), wanted - result.size());
            result.insert(result.end(), raw.begin(), raw.begin() + count);
            if (count == wanted && count < raw.size()) {
                prefixIndex = current;
                prefix = std::move(raw);
            }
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
        // The game thread still owns decoding, archive order, and publication.
        // Hash immutable replacements alongside the writes. Futures are
        // destroyed before meta, including on a short write or an exception.
        std::array<std::future<void>, 2> pending;
        const bool parallel = std::thread::hardware_concurrency() >= 4;
        auto hashChunk = [&](std::size_t i, const Bytes& bytes) {
            const auto hash = meta.data() + i * kChunkMeta;
            const auto run = [&bytes, hash] {
                Require(bytes.size() <= std::numeric_limits<ULONG>::max() &&
                        BCryptHash(BCRYPT_SHA1_ALG_HANDLE, nullptr, 0, const_cast<std::uint8_t*>(bytes.data()),
                                   static_cast<ULONG>(bytes.size()), hash, 20) >= 0,
                        "Unable to hash a converted mod chunk");
            };
            if (parallel && bytes.size() >= 256 * 1024) {
                for (auto& job : pending) {
                    if (job.valid()) {
                        if (job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) continue;
                        job.get();
                    }
                    try {
                        job = std::async(std::launch::async, run);
                        return;
                    } catch (const std::system_error&) {
                        break; // Fall back if a worker cannot be started.
                    }
                }
            }
            run();
        };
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
            const auto& bytes = replacement->second;
            hashChunk(i, bytes);
            Write(index, span + 5, 5, bytes.size(), true);
            for (std::size_t j = 0; j < bytes.size(); j += source.blockSize) {
                const auto size = std::min(source.blockSize, bytes.size() - j);
                addBlock(bytes, j, size, size, 0);
            }
        }
        for (auto& job : pending) if (job.valid()) job.get();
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

constexpr std::size_t kZenSummarySize = 64;
constexpr std::size_t kZenExportSize = 72;
constexpr std::uint64_t kNullObject = UINT64_MAX;
constexpr std::uint64_t kObjectIndexMask = (1ULL << 62) - 1;
constexpr std::wstring_view kGameRoot = L"/Game/";

std::wstring FoldName(std::wstring_view name) {
    if (name.empty()) return {};
    const auto length = static_cast<int>(name.size());
    std::wstring lower(name);
    Require(LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, name.data(), length,
                         lower.data(), length, nullptr, nullptr, 0) == length,
            "Could not normalize an IoStore name");
    return lower;
}

std::uint64_t PackageId(std::wstring_view name) {
    const auto lower = FoldName(name);
    return retrofits_cityhash64(reinterpret_cast<const std::uint8_t*>(lower.data()),
                               lower.size() * sizeof(wchar_t));
}

std::uint64_t PublicExportId(const std::wstring& sourceName, const std::wstring& exportPath) {
    return (2ULL << 62) | (PackageId(sourceName + L"/" + exportPath) & kObjectIndexMask);
}

void Append(Bytes& bytes, std::uint64_t value, std::size_t width) {
    const auto offset = bytes.size();
    bytes.resize(offset + width);
    Write(bytes, offset, width, value);
}

struct ZenPackage {
    struct NameEntry { std::size_t offset, size; std::uint64_t header; };
    std::vector<std::wstring> names;
    std::vector<NameEntry> nameEntries;
    std::size_t hashes{}, imports{}, exports{}, bundles{}, graph{}, end{};

    explicit ZenPackage(const Bytes& data) {
        const auto start = static_cast<std::size_t>(Read(data, 24, 4));
        const auto nameBytes = static_cast<std::size_t>(Read(data, 28, 4));
        hashes = static_cast<std::size_t>(Read(data, 32, 4));
        const auto hashBytes = static_cast<std::size_t>(Read(data, 36, 4));
        imports = static_cast<std::size_t>(Read(data, 40, 4));
        exports = static_cast<std::size_t>(Read(data, 44, 4));
        bundles = static_cast<std::size_t>(Read(data, 48, 4));
        graph = static_cast<std::size_t>(Read(data, 52, 4));
        end = graph + static_cast<std::size_t>(Read(data, 56, 4));
        Require(start == kZenSummarySize && hashes >= start && nameBytes <= hashes - start &&
                imports >= hashes && hashBytes >= 8 && hashBytes % 8 == 0 &&
                hashBytes == imports - hashes && imports <= exports && (exports - imports) % 8 == 0 &&
                exports <= bundles && (bundles - exports) % kZenExportSize == 0 &&
                bundles <= graph && graph <= data.size() && end <= data.size(),
                "Invalid Zen package layout");
        const auto nameEnd = start + nameBytes;
        auto pos = start;
        for (std::size_t i = 1; i < hashBytes / 8; ++i) {
            Require(pos <= nameEnd && nameEnd - pos >= 2, "Truncated Zen name table");
            const auto field = Read(data, pos, 2, true);
            pos += 2;
            const bool wide = (field & 0x8000) != 0;
            const auto count = static_cast<std::size_t>(field & 0x7fff);
            if (wide) pos += pos % 2;
            const std::size_t width = wide ? 2 : 1;
            Require(pos <= nameEnd && count <= (nameEnd - pos) / width, "Truncated Zen name");
            nameEntries.push_back({pos, count * width, field});
            if (wide) {
                std::wstring name(count, L'\0');
                std::memcpy(name.data(), data.data() + pos, count * width);
                names.push_back(std::move(name));
            } else {
                const auto* text = reinterpret_cast<const char*>(data.data() + pos);
                const auto length = static_cast<int>(count);
                const auto needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, length, nullptr, 0);
                Require(!length || needed, "Invalid UTF-8 in a Zen name");
                std::wstring name(needed, L'\0');
                if (needed) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, length, name.data(), needed);
                names.push_back(std::move(name));
            }
            pos += count * width;
        }
        Require(pos == nameEnd, "Unexpected data after Zen name table");
    }

    std::wstring Name(std::uint64_t value) const {
        const auto index = static_cast<std::size_t>(value & 0x3fffffff);
        Require(index < names.size(), "Zen name index out of range");
        const auto number = value >> 32;
        return number ? names[index] + L"_" + std::to_wstring(number - 1) : names[index];
    }

    std::wstring ExportPath(const Bytes& data, std::size_t entry) const {
        auto path = Name(Read(data, entry + 16, 8));
        auto outer = Read(data, entry + 24, 8);
        for (std::size_t depth = 0; (outer >> 62) == 0; ++depth) {
            const auto count = (bundles - exports) / kZenExportSize;
            Require(outer < count && depth < count, "Invalid Zen export outer chain");
            const auto parent = exports + static_cast<std::size_t>(outer) * kZenExportSize;
            path = Name(Read(data, parent + 16, 8)) + L"/" + path;
            outer = Read(data, parent + 24, 8);
        }
        return path;
    }
};

struct StockPackage {
    std::wstring renamed;
    std::size_t index, originalSize, exportCount, bundleCount;
    std::size_t rewrittenSize{};
};

using IdMap = std::map<std::uint64_t, std::uint64_t>;
using PackagePaths = std::map<std::wstring, std::wstring>;

constexpr std::size_t kMaxStockMetadata = 8 * 1024 * 1024;

Bytes ReadZenHeader(Container& source, const Chunk& chunk, Decompress decode) {
    const auto summary = source.ReadChunk(chunk, decode, kZenSummarySize);
    const auto length = Read(summary, 52, 4) + Read(summary, 56, 4);
    Require(length >= kZenSummarySize && length <= kMaxStockMetadata && length <= chunk.length,
            "Invalid stock outfit Zen header size");
    return source.ReadChunk(chunk, decode, static_cast<std::size_t>(length));
}

void RemapId(Bytes& data, std::size_t pos, const IdMap& ids) {
    const auto found = ids.find(Read(data, pos, 8));
    if (found != ids.end()) Write(data, pos, 8, found->second);
}

std::wstring RelocateName(std::wstring_view name, const PackagePaths& paths) {
    if (name.empty() || name.front() != L'/') return std::wstring(name);
    const auto dot = name.find(L'.', name.rfind(L'/'));
    const auto match = paths.find(FoldName(name.substr(0, dot)));
    if (match == paths.end()) return std::wstring(name);
    return dot == name.npos ? match->second : match->second + std::wstring(name.substr(dot));
}

Bytes RewriteZenPackage(const Bytes& data, const ZenPackage& zen, const PackagePaths& paths,
                        const std::wstring& nameRoot, const IdMap& packages, const IdMap& objects) {
    auto names = zen.names;
    for (auto& name : names) name = RelocateName(name, paths);
    // The summary may carry an FName number. Preserve that number and
    // relocate the raw name as well as the fully resolved path.
    for (const auto pos : {0u, 8u}) {
        const auto value = Read(data, pos, 8);
        const auto index = static_cast<std::size_t>(value & 0x3fffffff);
        if (value >> 32 && paths.count(FoldName(zen.Name(value)))) {
            const auto& original = zen.names[index];
            Require(FoldName(original).compare(0, kGameRoot.size(), L"/game/") == 0,
                    "Unexpected numbered package name");
            names[index] = nameRoot + original.substr(kGameRoot.size());
        }
    }
    Bytes output(data.begin(), data.begin() + kZenSummarySize);
    Bytes hashes;
    Append(hashes, Read(data, zen.hashes, 8), 8);
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto& name = names[i];
        if (name == zen.names[i]) {
            const auto& entry = zen.nameEntries[i];
            const auto offset = output.size();
            output.resize(offset + 2);
            Write(output, offset, 2, entry.header, true);
            if ((entry.header & 0x8000) && output.size() % 2) output.push_back(0);
            output.insert(output.end(), data.begin() + entry.offset, data.begin() + entry.offset + entry.size);
            Append(hashes, Read(data, zen.hashes + (i + 1) * 8, 8), 8);
            continue;
        }
        const bool wide = std::any_of(name.begin(), name.end(), [](wchar_t ch) { return ch > 127; });
        Require(name.size() <= 0x7fff, "Relocated Zen name is too long");
        const auto header = output.size();
        const auto width = wide ? sizeof(wchar_t) : 1;
        output.resize(header + 2);
        Write(output, header, 2, name.size() | (wide ? 0x8000 : 0), true);
        if (wide && output.size() % 2) output.push_back(0);
        for (const auto ch : name) Append(output, ch, width);
        const auto lower = FoldName(name);
        if (wide) {
            Append(hashes, retrofits_cityhash64(reinterpret_cast<const std::uint8_t*>(lower.data()),
                                               lower.size() * width), 8);
        } else {
            Bytes narrow;
            for (const auto ch : lower) narrow.push_back(static_cast<std::uint8_t>(ch));
            Append(hashes, retrofits_cityhash64(narrow.data(), narrow.size()), 8);
        }
    }
    Write(output, 28, 4, output.size() - kZenSummarySize);
    output.resize((output.size() + 7) & ~std::size_t{7});
    Write(output, 32, 4, output.size());
    output.insert(output.end(), hashes.begin(), hashes.end());
    const auto importStart = output.size();
    for (const auto pos : {40u, 44u, 48u, 52u}) {
        Write(output, pos, 4, Read(data, pos, 4) - zen.imports + importStart);
    }
    output.insert(output.end(), data.begin() + zen.imports, data.end());
    const auto moved = [&](std::size_t pos) { return pos - zen.imports + importStart; };
    for (auto pos = zen.imports; pos < zen.exports; pos += 8) RemapId(output, moved(pos), objects);
    for (auto pos = zen.exports; pos < zen.bundles; pos += kZenExportSize) {
        for (const auto field : {24u, 32u, 40u, 48u, 56u}) RemapId(output, moved(pos + field), objects);
    }
    if (zen.end != zen.graph) {
        Require(zen.end - zen.graph >= 4, "Truncated Zen dependency graph");
        auto pos = zen.graph + 4;
        const auto count = Read(data, zen.graph, 4);
        for (std::size_t i = 0; i < count; ++i) {
            Require(pos <= zen.end && zen.end - pos >= 12, "Invalid Zen dependency graph");
            RemapId(output, moved(pos), packages);
            const auto arcs = Read(data, pos + 8, 4);
            pos += 12;
            Require(arcs <= (zen.end - pos) / 8, "Invalid Zen dependency arcs");
            for (std::size_t j = 0; j < arcs; ++j, pos += 8) {
                if (Read(data, pos, 4) == 0xffffffffu) Write(output, moved(pos), 4, 0);
            }
        }
    }
    return output;
}

int StockBodyCharacter(std::wstring_view path) {
    constexpr std::wstring_view root = L"/game/character/player/";
    if (path.substr(0, root.size()) != root) return -1;
    path.remove_prefix(root.size());
    const auto model = path.find(L"/model/");
    if (model == path.npos) return -1;
    const auto leaf = path.substr(model + 7);
    if (leaf.size() != 9 || leaf[6] != L'_' ||
        leaf[7] < L'0' || leaf[7] > L'9' || leaf[8] < L'0' || leaf[8] > L'9' ||
        path.substr(0, leaf.size()) != leaf || path[leaf.size()] != L'_') return -1;
    for (int player = 0; player < player_roster::outfitCount; ++player) {
        if (leaf.substr(0, 6) == player_roster::characters[player].model) return player;
    }
    return -1;
}

bool HasEmptyLoosePak(const Path& input) {
    auto path = input;
    path.replace_extension(L".pak");
    const auto size = std::filesystem::file_size(path);
    if (size < 240 || size > 4096) return false;
    std::ifstream stream(path, std::ios::binary);
    const auto data = ReadAt(stream, 0, static_cast<std::size_t>(size));
    const auto footer = data.size() - 204;
    const auto index = static_cast<std::size_t>(Read(data, footer + 8, 8));
    const auto length = static_cast<std::size_t>(Read(data, footer + 16, 8));
    if (data[footer - 1] || Read(data, footer, 4) != 0x5a6f12e1 || Read(data, footer + 4, 4) != 11 ||
        index > footer || length > footer - index || length < 8) return false;
    const auto mountSize = Read(data, index, 4);
    return mountSize && mountSize <= length - 8 &&
           Read(data, index + 4 + static_cast<std::size_t>(mountSize), 4) == 0;
}

std::string Utf8(std::wstring_view name) {
    const auto length = static_cast<int>(name.size());
    const auto count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name.data(), length,
                                           nullptr, 0, nullptr, nullptr);
    Require(count > 0, "Invalid UTF-16 in an IoStore path");
    std::string result(count, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name.data(), length,
                        result.data(), count, nullptr, nullptr);
    return result;
}

Bytes BuildStockDirectory(const std::vector<std::pair<std::wstring, std::size_t>>& paths) {
    constexpr auto end = UINT32_MAX;
    std::vector<std::string> strings;
    std::map<std::wstring, std::uint32_t> names;
    std::vector<std::array<std::uint32_t, 4>> directories{{end, end, end, end}};
    std::vector<std::array<std::uint32_t, 3>> files;
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> children;
    auto insertName = [&](std::wstring name) {
        const auto [item, inserted] = names.emplace(std::move(name), static_cast<std::uint32_t>(strings.size()));
        if (inserted) strings.push_back(Utf8(item->first));
        return item->second;
    };
    for (const auto& [path, chunk] : paths) {
        std::uint32_t parent = 0;
        std::size_t start = 0;
        for (auto slash = path.find(L'/'); slash != path.npos; slash = path.find(L'/', start)) {
            const auto name = insertName(path.substr(start, slash - start));
            const auto [item, inserted] = children.emplace(std::make_pair(parent, name),
                                                           static_cast<std::uint32_t>(directories.size()));
            if (inserted) {
                directories.push_back({name, end, directories[parent][1], end});
                directories[parent][1] = item->second;
            }
            parent = item->second;
            start = slash + 1;
        }
        const auto file = insertName(path.substr(start));
        files.push_back({file, directories[parent][3], static_cast<std::uint32_t>(chunk)});
        directories[parent][3] = static_cast<std::uint32_t>(files.size() - 1);
    }
    Bytes output;
    const auto string = [&](std::string_view value) {
        Append(output, value.size() + 1, 4);
        output.insert(output.end(), value.begin(), value.end());
        output.push_back(0);
    };
    string("../../../End/Content/");
    Append(output, directories.size(), 4);
    for (const auto& dir : directories) for (const auto field : dir) Append(output, field, 4);
    Append(output, files.size(), 4);
    for (const auto& file : files) for (const auto field : file) Append(output, field, 4);
    Append(output, strings.size(), 4);
    for (const auto& entry : strings) string(entry);
    return output;
}

void RemapStockStore(Bytes& store, const std::map<std::uint64_t, StockPackage>& byId,
                     const IdMap& ids, std::uint64_t containerId) {
    const auto count = static_cast<std::size_t>(Read(store, 32, 4));
    Require(count == byId.size() && Read(store, 8, 4) == count, "Unsupported stock outfit package store");
    const auto start = 40 + 8 * count;
    const auto size = Read(store, start - 4, 4);
    Require(start <= store.size() && size <= store.size() - start && count <= size / 32,
            "Truncated stock outfit package store");
    std::unordered_set<std::uint64_t> seen;
    for (std::size_t i = 0; i < count; ++i) {
        const auto idOffset = 36 + i * 8;
        const auto id = Read(store, idOffset, 8);
        const auto entry = start + i * 32;
        const auto package = byId.find(id);
        Require(package != byId.end() && seen.insert(id).second, "Unknown stock outfit package store entry");
        const auto length = Read(store, entry, 8);
        const auto& info = package->second;
        Require((length & kObjectIndexMask) == info.originalSize &&
                Read(store, entry + 8, 4) == info.exportCount &&
                Read(store, entry + 12, 4) == info.bundleCount,
                "Stock outfit package store and export bundles disagree");
        RemapId(store, idOffset, ids);
        Write(store, entry, 8, (length & ~kObjectIndexMask) | info.rewrittenSize);
        const auto entries = Read(store, entry + 24, 4);
        const auto imports = entry + 24 + Read(store, entry + 28, 4);
        if (!entries) continue;
        Require(imports >= start + count * 32 && imports <= start + size &&
                entries <= (start + size - imports) / 8, "Invalid stock outfit package imports");
        for (std::size_t j = 0; j < entries; ++j) {
            const auto pos = static_cast<std::size_t>(imports + j * 8);
            Require(Read(store, pos, 8) != id, "Stock outfit package imports itself");
            RemapId(store, pos, ids);
        }
    }
    Write(store, 0, 8, containerId);
}

Report ConvertPackages(Container& source, Decompress decode, mesh_compatibility::Target target,
                       std::string_view rigRecipe, const ConversionOutput& beginConversion,
                       std::map<std::size_t, Bytes>& modified, const Bytes* recipeHeader,
                       std::optional<startup::Timer>& phase) {
    const auto repairs = ReadRigRepairs(rigRecipe);
    Report report;
    std::map<std::uint64_t, std::int64_t> changes;
    std::size_t headerIndex = source.chunkCount;
    constexpr std::size_t maxAsset = 256 * 1024 * 1024;
    for (std::size_t i = 0; i < source.chunkCount; ++i) {
        auto chunk = source.GetChunk(i);
        // Physical offsets still refer to the source. Recipes replace package
        // IDs and can change lengths before mesh conversion sees the export.
        Bytes* edited = nullptr;
        if (recipeHeader) {
            const auto id = kTocHeader + i * kChunkId;
            chunk.id = Read(*recipeHeader, id, 8);
            chunk.type = (*recipeHeader)[id + 11];
            const auto it = modified.find(i);
            if (it != modified.end()) {
                edited = &it->second;
                chunk.length = edited->size();
            }
        }
        if (chunk.type == kContainerHeader) {
            headerIndex = i;
        }
        if (chunk.type != kExportBundle || chunk.length < 64) {
            continue;
        }
        auto prefix = [&](std::size_t size) {
            if (!edited) return source.ReadChunk(chunk, decode, size);
            return Bytes(edited->begin(), edited->begin() + size);
        };
        auto inspection = prefix(64);
        const auto start = Read(inspection, 44, 4);
        const auto end = Read(inspection, 48, 4);
        Require(start >= 64 && end >= start && end <= chunk.length &&
                end <= 8 * 1024 * 1024 && (end - start) % 72 == 0, "Invalid Zen package exports");
        if (end > inspection.size()) inspection = prefix(static_cast<std::size_t>(end));
        const bool mesh = HasExportClass(inspection, kSkeletalMesh);
        const bool registration = HasExportClass(inspection, kCharacterRegistration);
        const auto hasName = [&](std::string_view name) {
            return std::search(inspection.begin(), inspection.end(), name.begin(), name.end()) != inspection.end();
        };
        const bool wardrobe = chunk.length <= 2 * 1024 * 1024 &&
            (hasName("ModConfiguration") || hasName("SlotToggles") || hasName("ColorMaterials") ||
             hasName("/DA_ModMetaData"));
        if (!mesh && !registration && !wardrobe) continue;
        Require(chunk.length <= maxAsset, "Mod asset exceeds the supported size");
        Bytes storage;
        if (!edited) {
            storage = inspection.size() == chunk.length ? std::move(inspection)
                                                       : source.ReadChunk(chunk, decode, maxAsset);
        }
        auto& data = edited ? *edited : storage;
        if (wardrobe) {
            if (!mesh && !registration) {
                if (edited) report.wardrobePackages.push_back(data);
                else report.wardrobePackages.push_back(std::move(storage));
                continue;
            }
            report.wardrobePackages.push_back(data);
        }
        // Warm scans already read these assets in full. Check rewritten mesh
        // chunks here without another read of the large texture payloads.
        if (!beginConversion && mesh && !source.GetBlock(chunk.offset / source.blockSize).method) {
            source.CheckChunkHash(i, data);
        }
        if (registration) {
            if (edited) report.characterRegistrations.push_back(data);
            else report.characterRegistrations.push_back(std::move(storage));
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
            if (!report.convertedMeshes) {
                Require(static_cast<bool>(beginConversion), "Cached mesh still needs conversion");
                if (!recipeHeader) phase.emplace(startup::Phase::Convert);
                report.outputDirectory = beginConversion();
            }
            if (result == mesh_compatibility::Result::Unchanged) converted = std::move(data);
            changes.emplace(chunk.id, static_cast<std::int64_t>(converted.size()) -
                                      static_cast<std::int64_t>(originalSize));
            modified.insert_or_assign(i, std::move(converted));
            ++report.convertedMeshes;
        }
    }
    if (report.convertedMeshes) {
        Require(headerIndex < source.chunkCount, "Mod container has no package header");
        auto it = modified.find(headerIndex);
        if (it == modified.end()) {
            it = modified.emplace(headerIndex, source.ReadChunk(source.GetChunk(headerIndex), decode, maxAsset)).first;
        }
        UpdatePackageLengths(it->second, changes);
    }
    return report;
}

} // namespace

mesh_compatibility::SkinWeights SongstressWeights(const Path& tocPath, std::string_view spec,
    int accessorySection, float tiaraHeight, Decompress decode) {
    const std::wstring costume(spec.begin(), spec.end());
    const auto id = PackageId(L"/Game/Character/Player/" + costume + L"/Model/" + costume.substr(0, 9));
    Container source(tocPath);
    Bytes package, bulk;
    for (std::size_t i = 0; i < source.chunkCount; ++i) {
        if (Read(source.toc, kTocHeader + i * kChunkId, 8) != id) continue;
        const auto chunk = source.GetChunk(i);
        if (chunk.type != kExportBundle && chunk.type != 3) continue;
        Require(chunk.length && chunk.length <= 64 * 1024 * 1024, "Invalid Songstress mesh size");
        auto& bytes = chunk.type == kExportBundle ? package : bulk;
        bytes = source.ReadChunk(chunk, decode, chunk.length);
        if (!package.empty() && !bulk.empty()) break;
    }
    return mesh_compatibility::WithoutTiara(package, bulk, accessorySection, tiaraHeight);
}

void ValidateCache(const Path& tocPath) {
    // Rebirth's UE4 PAKs have a SHA-1 of the primary index in their v11 footer.
    auto pak = tocPath;
    pak.replace_extension(L".pak");
    Require(std::filesystem::is_regular_file(pak), "Missing cached PAK");
    std::ifstream stream(pak, std::ios::binary);
    const auto size = std::filesystem::file_size(pak);
    constexpr std::size_t footerSize = 204;
    Require(size >= footerSize, "Truncated cached PAK");
    const auto footer = ReadAt(stream, size - footerSize, footerSize);
    const auto offset = Read(footer, 8, 8);
    const auto length = Read(footer, 16, 8);
    Require(Read(footer, 0, 4) == 0x5a6f12e1 && Read(footer, 4, 4) == 11 &&
            offset <= size - footerSize && length && length <= size - footerSize - offset &&
            length <= 128 * 1024 * 1024, "Invalid cached PAK index");
    auto index = ReadAt(stream, offset, static_cast<std::size_t>(length));
    CheckSha1(index, footer.data() + 24, "Cached PAK index hash mismatch");

    Container source(tocPath);
    Require(source.dataSize != 0, "Empty cached UCAS");
    for (std::size_t i = 0; i < source.blockCount; ++i) source.GetBlock(i);
    // Generated copies allocate whole blocks to each chunk. Bound the total
    // work even when a damaged TOC repeats the same large span many times.
    auto remainingBlocks = source.blockCount;
    for (std::size_t i = 0; i < source.chunkCount; ++i) {
        const auto chunk = source.GetChunk(i);
        const auto blocks = (chunk.length + source.blockSize - 1) / source.blockSize;
        Require(blocks <= remainingBlocks, "Overlapping cached IoStore chunks");
        remainingBlocks -= static_cast<std::size_t>(blocks);
        bool compressed = false;
        for (std::uint64_t pos = 0; pos < chunk.length; pos += source.blockSize) {
            const auto block = source.GetBlock(static_cast<std::size_t>((chunk.offset + pos) / source.blockSize));
            Require(block.rawSize >= std::min<std::uint64_t>(source.blockSize, chunk.length - pos),
                    "Truncated cached IoStore chunk");
            compressed |= block.method != 0;
        }
        if (chunk.type == kContainerHeader && !compressed && chunk.length <= 8 * 1024 * 1024) {
            auto header = source.ReadChunk(chunk, nullptr, static_cast<std::size_t>(chunk.length));
            source.CheckChunkHash(i, header);
        }
    }
    ReadAt(source.data, source.dataSize - 1, 1);
}

Sha256Digest Sha256(const Path& path) {
    return HashFile(path);
}

Report PrepareStockFit(const Path& tocPath, const Path& recipe, const Path& output, Decompress decode,
                       std::string_view rigRecipe, const startup::FreshHash& fresh) {
    std::optional<startup::Timer> phase(std::in_place, startup::Phase::Convert);
    const auto size = std::filesystem::file_size(recipe);
    Require(size >= 72 && size <= 16 * 1024 * 1024, "Invalid stock FIT recipe size");
    std::ifstream stream(recipe, std::ios::binary);
    const auto bytes = ReadAt(stream, 0, static_cast<std::size_t>(size));
    Require(!std::memcmp(bytes.data(), "RFSTOCK1", 8), "Unknown stock FIT recipe");
    auto casPath = tocPath;
    casPath.replace_extension(tocPath.extension() == L".rfutoc" ? L".rfucas" : L".ucas");
    Container source(tocPath);
    Digest tocHash{};
    Require(BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, source.toc.data(),
                       static_cast<ULONG>(source.toc.size()), tocHash.data(), static_cast<ULONG>(tocHash.size())) >= 0,
            "Could not verify stock FIT index");
    const auto casHash = fresh.Verify(casPath);
    Require(std::equal(tocHash.begin(), tocHash.end(), bytes.begin() + 8) &&
            std::equal(casHash.begin(), casHash.end(), bytes.begin() + 40),
            "Stock FIT source does not match the version pinned by the Collection");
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
    auto report = ConvertPackages(source, decode, mesh_compatibility::Target::Rebirth105,
                                  rigRecipe, [&] { return output; }, modified, &header, phase);
    WriteCopy(source, Path(tocPath).replace_extension(L".utoc"), output, modified, &header, &directory, &pak);
    return report;
}

std::vector<StockOutfit> PrepareAutomaticStockFit(const Path& tocPath, const Path& output,
    std::wstring_view plugin, Decompress decode, bool& recognized) {
    std::optional<startup::Timer> phase(std::in_place, startup::Phase::Inspect);
    recognized = false;
    if (!HasEmptyLoosePak(tocPath)) return {};
    Container source(tocPath);
    const auto nameRoot = L"/Game/RetroFITS/" + std::wstring(plugin) + L"/";
    constexpr std::size_t maxAsset = 256 * 1024 * 1024;
    std::map<std::uint64_t, StockPackage> byId;
    std::array<std::wstring, player_roster::outfitCount> bodies;
    std::array<bool, player_roster::outfitCount> usesDefaultSlot{};
    PackagePaths paths;
    IdMap ids, objects;
    std::unordered_set<std::uint64_t> targetIds;
    std::map<std::wstring, std::uint8_t> weapons;
    std::map<std::wstring, std::wstring> donors;
    bool weaponAssetsOnly = true;
    // Keep texture-only packs and gameplay mods on the native mount path.
    for (std::size_t i = 0; i < source.chunkCount; ++i) {
        const auto chunk = source.GetChunk(i);
        if (chunk.type != kExportBundle) continue;
        const auto data = ReadZenHeader(source, chunk, decode);
        const ZenPackage zen(data);
        const auto name = zen.Name(Read(data, 0, 8));
        const auto lower = FoldName(name);
        const auto character = StockBodyCharacter(lower);
        const auto owner = loose_weapon::Player(lower);
        if (lower.rfind(L"/game/character/weapon/", 0) != 0) weaponAssetsOnly = false;
        if ((character >= 0 || owner >= 0) && HasExportClass(data, kSkeletalMesh)) {
            const auto leaf = name.substr(name.rfind(L'/') + 1);
            for (auto entry = zen.exports; entry < zen.bundles; entry += kZenExportSize) {
                if (Read(data, entry + 32, 8) != kSkeletalMesh ||
                    zen.Name(Read(data, entry + 16, 8)) != leaf ||
                    Read(data, entry + 24, 8) != kNullObject) continue;
                if (owner >= 0) {
                    weapons.emplace(name, static_cast<std::uint8_t>(owner));
                    auto donor = loose_weapon::Donor(name, zen.names);
                    if (!donor.empty()) donors.emplace(name, std::move(donor));
                    break;
                }
                recognized = true;
                const bool standard = leaf.compare(leaf.size() - 3, 3, L"_00") == 0;
                auto& current = bodies[character];
                if (!usesDefaultSlot[character] && (standard || current.empty() || name < current)) {
                    current = name;
                    usesDefaultSlot[character] = standard;
                }
                break;
            }
        }
    }
    if (!recognized && (!weaponAssetsOnly || weapons.empty())) return {};
    recognized = true;
    phase.emplace(startup::Phase::Convert);
    // Build both ID maps before editing any package so imports between
    // this container's packages move together.
    for (std::size_t i = 0; i < source.chunkCount; ++i) {
        const auto chunk = source.GetChunk(i);
        if (chunk.type != kExportBundle) continue;
        const auto data = ReadZenHeader(source, chunk, decode);
        const ZenPackage zen(data);
        const auto name = zen.Name(Read(data, 0, 8));
        const auto lower = FoldName(name);
        Require(lower.compare(0, kGameRoot.size(), L"/game/") == 0 &&
                lower.find_first_of(L"\\:\t\r\n") == lower.npos && lower.find(L"//") == lower.npos &&
                lower.find(L"/../") == lower.npos && lower.find(L"/./") == lower.npos &&
                PackageId(name) == chunk.id, "Unsupported package path in a loose IoStore mod");
        auto renamed = nameRoot + name.substr(kGameRoot.size());
        auto renamedId = PackageId(renamed);
        const auto exports = (zen.bundles - zen.exports) / kZenExportSize;
        const auto slots = (zen.graph - zen.bundles) / 8;
        Require((zen.graph - zen.bundles) % 8 == 0 && exports && slots > 2 * exports,
                "Invalid stock outfit export bundle table");
        const auto bundles = slots - exports * 2;
        std::vector<bool> covered(2 * exports);
        for (std::size_t j = 0; j < bundles; ++j) {
            const auto bundle = zen.bundles + j * 8;
            const auto start = Read(data, bundle, 4);
            const auto length = Read(data, bundle + 4, 4);
            Require(start <= covered.size() && length <= covered.size() - start,
                    "Invalid stock outfit export bundle bounds");
            for (auto k = start; k < start + length; ++k) {
                Require(!covered[k], "Overlapping stock outfit export bundles");
                covered[k] = true;
            }
        }
        Require(std::all_of(covered.begin(), covered.end(), [](bool value) { return value; }),
                "Incomplete stock outfit export bundle table");
        std::fill(covered.begin(), covered.end(), false);
        for (std::size_t j = 0; j < covered.size(); ++j) {
            const auto entry = zen.bundles + (bundles + j) * 8;
            const auto index = Read(data, entry, 4);
            const auto command = Read(data, entry + 4, 4);
            Require(index < exports && command < 2 && !covered[index * 2 + command],
                    "Invalid stock outfit export bundle entry");
            covered[index * 2 + command] = true;
        }
        Require(ids.emplace(chunk.id, renamedId).second && targetIds.insert(renamedId).second &&
                paths.emplace(lower, renamed).second, "Conflicting stock outfit package IDs");
        byId.emplace(chunk.id, StockPackage{std::move(renamed), i,
            static_cast<std::size_t>(chunk.length), exports, bundles});
    }
    // Split meshes sometimes reference support assets in their new folder
    // but only ship the mesh. Prefer bundled resources over the donor's.
    for (const auto& [mesh, donor] : donors) {
        for (const auto* suffix : {L"_Skeleton", L"_vfx"}) {
            const auto from = mesh + suffix;
            const auto to = donor + suffix;
            if (paths.count(FoldName(from))) continue;
            const auto target = RelocateName(to, paths);
            const auto leaf = from.substr(from.rfind(L'/') + 1);
            paths.emplace(FoldName(from), target);
            ids.emplace(PackageId(from), PackageId(target));
            objects.emplace(PublicExportId(from, leaf), PublicExportId(target, leaf));
        }
    }
    for (const auto& [id, package] : byId) {
        const auto chunk = source.GetChunk(package.index);
        const auto data = ReadZenHeader(source, chunk, decode);
        const ZenPackage zen(data);
        const auto owner = zen.Name(Read(data, 8, 8));
        auto movedOwner = RelocateName(owner, paths);
        Require(movedOwner != owner, "Unexpected stock outfit source package name");
        for (auto pos = zen.exports; pos < zen.bundles; pos += kZenExportSize) {
            const auto old = Read(data, pos + 56, 8);
            if (old == kNullObject) continue;
            const auto path = zen.ExportPath(data, pos);
            const auto next = PublicExportId(movedOwner, path);
            Require(old == PublicExportId(owner, path) && objects.emplace(old, next).second,
                    "Conflicting stock outfit export IDs");
        }
    }
    std::map<std::size_t, Bytes> modified;
    for (auto& [id, package] : byId) {
        const auto chunk = source.GetChunk(package.index);
        Require(chunk.length <= maxAsset, "Stock outfit package is too large");
        const auto data = source.ReadChunk(chunk, decode, package.originalSize);
        const ZenPackage zen(data);
        auto rewritten = RewriteZenPackage(data, zen, paths, nameRoot, ids, objects);
        if (HasExportClass(data, kSkeletalMesh)) {
            Bytes compatible;
            const auto result = mesh_compatibility::ConvertPackage(rewritten, compatible,
                                                                  mesh_compatibility::Target::Rebirth105);
            Require(result != mesh_compatibility::Result::Unsupported, "Unsupported loose outfit skeletal mesh layout");
            if (result == mesh_compatibility::Result::Converted) rewritten = std::move(compatible);
        }
        package.rewrittenSize = rewritten.size();
        modified.emplace(package.index, std::move(rewritten));
    }

    Bytes header(source.toc.begin(), source.toc.begin() + source.spanTable);
    const auto cid = PackageId(plugin);
    Write(header, 56, 8, cid);
    std::vector<std::pair<std::wstring, std::size_t>> filePaths;
    std::unordered_set<std::wstring> indexedPaths;
    bool foundStore = false;
    for (std::size_t i = 0; i < source.chunkCount; ++i) {
        const auto chunk = source.GetChunk(i);
        const auto offset = kTocHeader + i * kChunkId;
        if (chunk.type == kContainerHeader) {
            const auto originalCid = Read(source.toc, 56, 8);
            Require(!foundStore && chunk.id == originalCid && chunk.length <= kMaxStockMetadata,
                    "Invalid stock outfit container header");
            auto store = source.ReadChunk(chunk, decode, kMaxStockMetadata);
            Require(Read(store, 0, 8) == originalCid, "Conflicting stock outfit container IDs");
            RemapStockStore(store, byId, ids, cid);
            modified.emplace(i, std::move(store));
            Write(header, offset, 8, cid);
            foundStore = true;
            continue;
        }
        const auto package = byId.find(chunk.id);
        Require(package != byId.end(), "Stock outfit data belongs to a different container");
        const wchar_t* extension = nullptr;
        switch (chunk.type) {
        case kExportBundle: extension = L".uasset"; break;
        case 3: extension = L".ubulk"; break;
        case 4: extension = L".uptnl"; break;
        default: throw std::runtime_error("Unexpected chunk type in a loose outfit archive");
        }
        auto path = package->second.renamed.substr(kGameRoot.size()) + extension;
        Require(indexedPaths.insert(FoldName(path)).second, "Duplicate loose outfit file path");
        filePaths.emplace_back(std::move(path), i);
        RemapId(header, offset, ids);
    }
    Require(foundStore, "Loose outfit has no package store");
    auto directory = BuildStockDirectory(filePaths);
    Write(header, 48, 4, directory.size());
    Write(header, 80, 1, Read(header, 80, 1) | 8); // Indexed, with a rebuilt directory.
    WriteCopy(source, tocPath, output, modified, &header, &directory);
    std::vector<StockOutfit> outfits;
    for (std::size_t player = 0; player < bodies.size(); ++player) {
        const auto& body = bodies[player];
        if (body.empty()) continue;
        auto mesh = paths.at(FoldName(body)) + L"." + body.substr(body.rfind(L'/') + 1);
        outfits.push_back({static_cast<std::uint8_t>(player), Utf8(mesh)});
    }
    for (const auto& [name, player] : weapons) {
        auto mesh = paths.at(FoldName(name)) + L"." + name.substr(name.rfind(L'/') + 1);
        outfits.push_back({player, Utf8(mesh), true});
    }
    return outfits;
}

Report Prepare(const Path& tocPath, const ConversionOutput& beginConversion, Decompress decode,
               mesh_compatibility::Target target, std::string_view rigRecipe) {
    std::optional<startup::Timer> phase(std::in_place, startup::Phase::Inspect);
    Container source(tocPath);
    std::map<std::size_t, Bytes> modified;
    auto report = ConvertPackages(source, decode, target, rigRecipe, beginConversion, modified, nullptr, phase);
    if (report.convertedMeshes) WriteCopy(source, tocPath, report.outputDirectory, modified);
    return report;
}

} // namespace mod_containers
