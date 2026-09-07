// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include <string>

namespace fusion {
namespace debugviewpp {

struct QuickFilterState
{
    std::wstring text;
    bool exclude   = false;
    bool highlight = false;
    bool token     = false;
    bool track     = false;
    bool stop      = false;

    bool IsEmpty() const { return text.empty(); }

    bool operator==(const QuickFilterState& o) const
    {
        return text == o.text && exclude == o.exclude && highlight == o.highlight &&
               token == o.token && track == o.track && stop == o.stop;
    }
    bool operator!=(const QuickFilterState& o) const { return !(*this == o); }
};

} // namespace debugviewpp
} // namespace fusion
