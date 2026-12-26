// Standalone regression tests for either game's compression manager.
// SPDX-License-Identifier: GPL-3.0-only
#include "Compression.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <vector>

namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { \
    std::cerr << __LINE__ << ": " << #condition << '\n'; ++failures; } } while (false)

constexpr UnsignedByte guard = 0xa5;

void roundTrip(std::vector<UnsignedByte> payload, CompressionType type)
{
    const Int size = static_cast<Int>(payload.size());
    const Int capacity = CompressionManager::getMaxCompressedSize(size, type);
    CHECK(capacity > size + 8);
    if (capacity <= 0)
        return;

    // Deliberately misalign both the compressed header and output buffer.
    std::vector<UnsignedByte> packed(static_cast<size_t>(capacity) + 2, guard);
    auto *data = packed.data() + 1;
    const Int packedSize = CompressionManager::compressData(type, payload.data(), size, data, capacity);
    if (packedSize <= 8 || packedSize > capacity) {
        std::cerr << "Compression failed: type " << type << ", size " << size << '\n';
        ++failures;
        return;
    }
    CHECK(packed.front() == guard && packed.back() == guard);
    CHECK(CompressionManager::isDataCompressed(data, packedSize) == TRUE);
    CHECK(CompressionManager::getCompressionType(data, packedSize) == type);
    CHECK(CompressionManager::getUncompressedSize(data, packedSize) == size);

    std::vector<UnsignedByte> unpacked(payload.size() + 2, guard);
    // Decode an exact allocation too: caller-owned streams need no spare bytes.
    std::vector<UnsignedByte> stream(data, data + packedSize);
    CHECK(CompressionManager::decompressData(stream.data(), packedSize, unpacked.data() + 1, size) == size);
    CHECK(std::equal(payload.begin(), payload.end(), unpacked.begin() + 1));
    CHECK(unpacked.front() == guard && unpacked.back() == guard);

    // Exact-sized output must work too, even though it is below the bound.
    std::vector<UnsignedByte> exact(static_cast<size_t>(packedSize) + 2, guard);
    CHECK(CompressionManager::compressData(type, payload.data(), size, exact.data() + 1, packedSize) == packedSize);
    CHECK(exact.front() == guard && exact.back() == guard);

    // A one-byte-short destination must fail without overwriting its boundary.
    std::vector<UnsignedByte> small(static_cast<size_t>(packedSize) + 1, guard);
    CHECK(CompressionManager::compressData(type, payload.data(), size, small.data() + 1, packedSize - 1) == 0);
    CHECK(small.front() == guard && small.back() == guard);
    std::fill(unpacked.begin(), unpacked.end(), guard);
    CHECK(CompressionManager::decompressData(data, packedSize, unpacked.data() + 1, size - 1) == 0);
    CHECK(std::all_of(unpacked.begin(), unpacked.end(), [](UnsignedByte b) { return b == guard; }));
}

void edgeCases()
{
    std::array<UnsignedByte, 64> plain{};
    std::array<UnsignedByte, 64> output{};
    CHECK(CompressionManager::getPreferredCompression() == COMPRESSION_REFPACK);
    CHECK(CompressionManager::isDataCompressed(plain.data(), 64) == FALSE);
    CHECK(CompressionManager::getCompressionType(plain.data(), 64) == COMPRESSION_NONE);
    CHECK(CompressionManager::getUncompressedSize(plain.data(), 64) == 64);
    CHECK(CompressionManager::decompressData(plain.data(), 64, output.data(), 64) == 0);
    for (Int len = 0; len < 8; ++len) {
        CHECK(CompressionManager::getCompressionType(plain.data(), len) == COMPRESSION_NONE);
        CHECK(CompressionManager::isDataCompressed(plain.data(), len) == FALSE);
        CHECK(CompressionManager::getUncompressedSize(plain.data(), len) == len);
        CHECK(CompressionManager::decompressData(plain.data(), len, output.data(), 64) == 0);
        CHECK(CompressionManager::compressData(COMPRESSION_REFPACK, plain.data(), 64, output.data(), len) == 0);
    }
    CHECK(CompressionManager::getCompressionType(nullptr, 8) == COMPRESSION_NONE);
    CHECK(CompressionManager::compressData(COMPRESSION_REFPACK, nullptr, 64, output.data(), 64) == 0);
    CHECK(CompressionManager::compressData(COMPRESSION_REFPACK, plain.data(), 0, output.data(), 64) == 0);
    CHECK(CompressionManager::compressData(COMPRESSION_REFPACK, plain.data(), -1, output.data(), 64) == 0);
    CHECK(CompressionManager::decompressData(nullptr, 8, output.data(), 64) == 0);
    CHECK(CompressionManager::getMaxCompressedSize(-1, COMPRESSION_REFPACK) == 0);
    CHECK(CompressionManager::getMaxCompressedSize(std::numeric_limits<Int>::max(), COMPRESSION_REFPACK) == 0);
    CHECK(CompressionManager::getMaxCompressedSize(std::numeric_limits<Int>::max(), COMPRESSION_ZLIB5) == 0);
    CHECK(CompressionManager::getMaxCompressedSize(0x1000000, COMPRESSION_BTREE) == 0);

    // NOX metadata remains readable without the stripped proprietary codec.
    std::array<UnsignedByte, 9> nox{};
    memcpy(nox.data() + 1, "NOX", 4);
    const Int originalSize = 42;
    memcpy(nox.data() + 5, &originalSize, sizeof(originalSize));
    CHECK(CompressionManager::getCompressionType(nox.data() + 1, 8) == COMPRESSION_NOXLZH);
    CHECK(CompressionManager::isDataCompressed(nox.data() + 1, 8) == TRUE);
    CHECK(CompressionManager::getUncompressedSize(nox.data() + 1, 8) == originalSize);
#ifndef CNC_ENABLE_NOXLZH
    CHECK(CompressionManager::getMaxCompressedSize(64, COMPRESSION_NOXLZH) == 0);
    CHECK(CompressionManager::compressData(COMPRESSION_NOXLZH, plain.data(), 64, output.data(), 64) == 0);
    CHECK(CompressionManager::decompressData(nox.data() + 1, 8, output.data(), 64) == 0);
#endif
    for (Int type = COMPRESSION_NONE; type <= COMPRESSION_HUFF; ++type) {
        CHECK(CompressionManager::getCompressionNameByType(static_cast<CompressionType>(type)) != nullptr);
        CHECK(CompressionManager::getDecompressionNameByType(static_cast<CompressionType>(type)) != nullptr);
    }
    const auto unknown = static_cast<CompressionType>(15);
    CHECK(strcmp(CompressionManager::getCompressionNameByType(unknown), "Unknown compression") == 0);
    CHECK(strcmp(CompressionManager::getDecompressionNameByType(unknown), "d_Unknown") == 0);
}
} // namespace

int main()
{
    edgeCases();
    std::vector<CompressionType> types{COMPRESSION_REFPACK, COMPRESSION_HUFF, COMPRESSION_BTREE};
    for (Int type = COMPRESSION_ZLIB1; type <= COMPRESSION_ZLIB9; ++type)
        types.push_back(static_cast<CompressionType>(type));
    int cases = 0;
    for (const size_t size : {1u, 2u, 3u, 4u, 7u, 31u, 256u, 4096u, 32768u}) {
        for (int shape = 0; shape < 4; ++shape) {
            std::vector<UnsignedByte> payload(size, 0);
            uint32_t state = 0x12345678;
            const char text[] = "Command and Conquer Generals: Zero Hour. ";
            for (size_t i = 0; i < size; ++i) {
                state = state * 1664525u + 1013904223u;
                if (shape == 1)
                    payload[i] = static_cast<UnsignedByte>(text[i % (sizeof(text) - 1)]);
                else if (shape == 2)
                    payload[i] = i % 16 < 12 ? 0 : static_cast<UnsignedByte>(i);
                else if (shape == 3)
                    payload[i] = static_cast<UnsignedByte>(state >> 24);
            }
            for (const auto type : types) {
                roundTrip(payload, type);
                ++cases;
            }
        }
    }
    if (failures) {
        std::cerr << failures << " failed checks\n";
        return 1;
    }
    std::cout << cases << " compression round trips and edge cases passed\n";
    return 0;
}
