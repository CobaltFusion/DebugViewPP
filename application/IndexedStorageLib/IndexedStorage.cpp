// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include <algorithm>
#include <vector>
#include "IndexedStorageLib/IndexedStorage.h"
#include "snappy.h"

namespace fusion {
namespace indexedstorage {

const int blockSize = 400;

bool VectorStorage::Empty() const
{
    return m_storage.empty();
}

void VectorStorage::Clear()
{
    m_storage.clear();
    m_storage.shrink_to_fit();
}

size_t VectorStorage::Add(const std::string& value)
{
    m_storage.push_back(value);
    return m_storage.size() - 1;
}

size_t VectorStorage::Count() const
{
    return m_storage.size();
}

std::string VectorStorage::operator[](size_t i) const
{
    return m_storage[i];
}

void VectorStorage::shrink_to_fit()
{
    m_storage.shrink_to_fit();
}

bool SnappyStorage::Empty() const
{
    return m_storage.empty();
}

void SnappyStorage::Clear()
{
    m_storage.clear();
    m_storage.shrink_to_fit();

    m_readData.clear();
    m_readData.shrink_to_fit();
    m_readOffsets.clear();
    m_readOffsets.shrink_to_fit();
    m_readBlockIndex = UNSET_VALUE;

    m_writeList.clear();
    m_writeList.shrink_to_fit();
    m_writeBlockIndex = 0;
    m_firstBlock = 0;
}

size_t SnappyStorage::Add(const std::string& value)
{
    auto id = m_writeList.size();
    m_writeList.push_back(value);
    auto result = m_writeBlockIndex * blockSize + id;
    if (id == blockSize - 1)
    {
        std::string test = Compress(m_writeList);
        m_storage.push_back(test);
        m_writeList.clear();
        ++m_writeBlockIndex;
    }
    return result;
}

size_t SnappyStorage::Count() const
{
    return m_storage.size();
}

std::string SnappyStorage::operator[](size_t i)
{
    return std::string(View(i));
}

size_t SnappyStorage::GetBlockIndex(size_t index)
{
    return index / blockSize;
}

size_t SnappyStorage::GetRelativeIndex(size_t index)
{
    return index % blockSize;
}

void SnappyStorage::ReadBlock(size_t blockId)
{
    const auto& block = m_storage[blockId - m_firstBlock];
    m_readData.clear();
    snappy::Uncompress(block.data(), block.size(), &m_readData);

    m_readOffsets.clear();
    for (size_t begin = 0; begin < m_readData.size();)
    {
        m_readOffsets.push_back(begin);
        const auto end = m_readData.find('\0', begin);
        begin = end == std::string::npos ? m_readData.size() : end + 1;
    }
    m_readOffsets.push_back(m_readData.size());
    m_readBlockIndex = blockId;
}

std::string_view SnappyStorage::View(size_t index)
{
    auto blockId = GetBlockIndex(index);
    auto id = GetRelativeIndex(index);

    if (blockId == m_writeBlockIndex)
    {
        return id < m_writeList.size() ? std::string_view(m_writeList[id]) : std::string_view();
    }

    if (blockId != m_readBlockIndex)
    {
        ReadBlock(blockId);
    }
    if (id + 1 >= m_readOffsets.size())
    {
        return {};
    }
    const auto begin = m_readOffsets[id];
    const auto end = std::min(m_readOffsets[id + 1], m_readData.size());
    // every string is followed by its '\0' except when the data is cut short
    return std::string_view(m_readData).substr(begin, end > begin && m_readData[end - 1] == '\0' ? end - begin - 1 : end - begin);
}

size_t SnappyStorage::DropFront(size_t count)
{
    const size_t blocks = std::min(count / blockSize, m_storage.size());
    if (blocks == 0)
    {
        return 0;
    }

    m_storage.erase(m_storage.begin(), m_storage.begin() + static_cast<std::ptrdiff_t>(blocks));
    m_firstBlock += blocks;
    if (m_readBlockIndex != UNSET_VALUE && m_readBlockIndex < m_firstBlock)
    {
        m_readBlockIndex = UNSET_VALUE;
        m_readData.clear();
        m_readOffsets.clear();
    }
    return blocks * blockSize;
}

std::string SnappyStorage::Compress(const std::vector<std::string>& value) const
{
    std::vector<char> raw;
    for (auto& s : value)
    {
        for (auto t : s)
        {
            raw.push_back(t);
        }
        raw.push_back('\0');
    }
    std::string data;
    snappy::Compress(&raw[0], raw.size(), &data);
    return data;
}

std::vector<std::string> SnappyStorage::Decompress(const std::string& value)
{
    std::vector<std::string> vec;

    std::string data;
    snappy::Uncompress(value.c_str(), value.size(), &data);

    for (auto it = data.begin(); it != data.end(); ++it)
    {
        auto begin = it;
        while (*it)
            ++it; // cppcheck : Message: The iterator incrementing is suspicious - it is incremented at line 150 and then at line 146. The loop might unintentionally skip an element in the container. There is no comparison between these increments to prevent that the iterator is incremented beyond the end.
        vec.emplace_back(begin, it);
    }
    return vec;
}

void SnappyStorage::shrink_to_fit()
{
    m_readData.shrink_to_fit();
    m_readOffsets.shrink_to_fit();
    m_writeList.shrink_to_fit();
    m_storage.shrink_to_fit();
}

} // namespace indexedstorage
} // namespace fusion
