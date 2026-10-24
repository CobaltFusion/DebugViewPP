// application/DebugViewpp/FileDialogFilter.cpp
#include "FileDialogFilter.h"

namespace fusion {
namespace debugviewpp {

std::vector<FilterEntry> ParseFilterString(const wchar_t* zeroSeparated)
{
    std::vector<FilterEntry> entries;
    if (zeroSeparated == nullptr)
        return entries;

    const wchar_t* p = zeroSeparated;
    while (*p != L'\0')
    {
        const std::wstring name = p;
        p += name.size() + 1;
        if (*p == L'\0')
            break; // a name without a pattern
        const std::wstring pattern = p;
        p += pattern.size() + 1;
        entries.push_back({name, pattern});
    }
    return entries;
}

} // namespace debugviewpp
} // namespace fusion
