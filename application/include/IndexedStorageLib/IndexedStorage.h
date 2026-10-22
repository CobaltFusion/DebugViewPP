// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include <vector>
#include <string>
#include <string_view>
#include <limits>

namespace fusion {
namespace indexedstorage {

inline constexpr size_t UNSET_VALUE = std::numeric_limits<size_t>::max();

class VectorStorage
{
public:
    [[nodiscard]] bool Empty() const;
    void Clear();
    size_t Add(const std::string& value);
    [[nodiscard]] size_t Count() const;
    std::string operator[](size_t i) const;
    void shrink_to_fit();

private:
    std::vector<std::string> m_storage;
};

class SnappyStorage
{
public:
    SnappyStorage() = default;

    [[nodiscard]] bool Empty() const;
    void Clear();
    size_t Add(const std::string& value);
    [[nodiscard]] size_t Count() const;
    std::string operator[](size_t i);
    // Like operator[] without copying the string, the view is valid until the next call of this class.
    std::string_view View(size_t i);

    // Frees the oldest strings to limit memory usage, the index of the other strings does not change. Strings are stored in
    // compressed blocks, only complete blocks are freed. Returns the number of strings that were freed (a multiple of the block size,
    // which is less than 'count' when that is not a multiple of it), the strings with an index lower than that are no longer available.
    size_t DropFront(size_t count);

    [[nodiscard]] std::string Compress(const std::vector<std::string>& value) const;
    static std::vector<std::string> Decompress(const std::string& value);
    void shrink_to_fit();

private:
    static size_t GetBlockIndex(size_t index);
    static size_t GetRelativeIndex(size_t index);
    void ReadBlock(size_t blockId);

    size_t m_firstBlock = 0; // the blocks before this one were freed
    size_t m_writeBlockIndex = 0;
    size_t m_readBlockIndex = UNSET_VALUE;
    std::string m_readData;            // the decompressed block that was read last, the strings are separated by a '\0'
    std::vector<size_t> m_readOffsets; // the start of each string in m_readData, and the size of m_readData at the end
    std::vector<std::string> m_writeList;
    std::vector<std::string> m_storage;
};

} // namespace indexedstorage
} // namespace fusion
