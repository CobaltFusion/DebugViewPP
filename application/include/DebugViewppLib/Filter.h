// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include "MatchType.h"
#include "FilterType.h"
#include "Regex.h"

#include "atlbase.h"

#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

namespace fusion {
namespace debugviewpp {

using MatchColors = std::unordered_map<std::string, COLORREF>;

struct Filter
{
    Filter();
    Filter(const std::string& text, MatchType::type matchType, FilterType::type filterType, COLORREF bgColor = RGB(255, 255, 255), COLORREF fgColor = RGB(0, 0, 0), bool enable = true, bool matched = false);

    std::string text;
    Regex re;
    MatchType::type matchType;
    FilterType::type filterType;
    COLORREF bgColor;
    COLORREF fgColor;
    bool enable;
    bool matched;
    bool temporary = false; // added from a context menu: lives with the view, is not saved in the registry
};

struct LogFilter
{
    std::vector<Filter> messageFilters;
    std::vector<Filter> processFilters;
};

// the temporary filters are skipped, the others are numbered without a gap
void SaveFilterSettings(const std::vector<Filter>& filters, CRegKey& reg);
void LoadFilterSettings(std::vector<Filter>& filters, CRegKey& reg);

// true if the filters are defined in the same way: the same text, types, colors and enabled state. The state of a filter (a 'once' filter that
// matched already) and the compiled regular expression are not compared.
bool SameDefinition(const Filter& a, const Filter& b);
bool SameDefinition(const std::vector<Filter>& a, const std::vector<Filter>& b);
bool SameDefinition(const LogFilter& a, const LogFilter& b);

// true if an enabled Include or Exclude filter is in the message or the process filters (the other types and the disabled filters do not count).
bool HasActiveIncludeExclude(const LogFilter& filter);
// removes the enabled Include and Exclude filters of both lists and leaves the others as they are; returns how many were removed.
std::size_t RemoveActiveIncludeExclude(LogFilter& filter);

bool IsIncluded(std::vector<Filter>& filters, std::string_view text, MatchColors& matchColors);
bool MatchFilterType(const std::vector<Filter>& filters, FilterType::type type, std::string_view text);

std::string MatchKey(const RegexMatch& match, MatchType::type matchType);

// Temporary backward compatibilty for loading FilterType::MatchColor:
Filter MakeFilter(const std::string& text, MatchType::type matchType, FilterType::type filterType, COLORREF bgColor = RGB(255, 255, 255), COLORREF fgColor = RGB(0, 0, 0), bool enable = true, bool matched = false);

} // namespace debugviewpp
} // namespace fusion
