// application/DebugViewpp/FileDialogFilter.h
#pragma once
#include <string>
#include <vector>

namespace fusion {
namespace debugviewpp {

struct FilterEntry
{
    std::wstring name;
    std::wstring pattern;
};

// The filter string of the common dialogs (OPENFILENAME): pairs name/pattern separated by '\0', ended by "\0\0". A name without a
// pattern is ignored. A null pointer or an empty string gives no entry.
std::vector<FilterEntry> ParseFilterString(const wchar_t* zeroSeparated);

} // namespace debugviewpp
} // namespace fusion
