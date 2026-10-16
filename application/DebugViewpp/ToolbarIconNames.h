// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#pragma once

#include <cstddef>
#include <string>
#include <vector>
#include <windows.h>

// Requires resource.h and atlres.h (ID_FILE_OPEN) to be included first.

namespace fusion {
namespace debugviewpp {

// A toolbar command and the base name of its icon file in an icon set (without the ".ico" extension).
struct IconCommand
{
    UINT id;
    const wchar_t* name;
};

#define DV_ICON_COMMAND(id) \
    {                       \
        id, L## #id         \
    }

// The 15 buttons of the main toolbar, in toolbar order.
inline const std::vector<IconCommand>& GetIconCommands()
{
    static const std::vector<IconCommand> commands = {
        DV_ICON_COMMAND(ID_FILE_OPEN),
        DV_ICON_COMMAND(ID_FILE_SAVE_LOG),
        DV_ICON_COMMAND(ID_VIEW_COPY),
        DV_ICON_COMMAND(ID_LOG_CLEAR),
        DV_ICON_COMMAND(ID_LOG_PAUSE),
        DV_ICON_COMMAND(ID_LOG_DISPLAY_PAUSE),
        DV_ICON_COMMAND(ID_VIEW_SCROLL),
        DV_ICON_COMMAND(ID_VIEW_TIME),
        DV_ICON_COMMAND(ID_OPTIONS_FONT),
        DV_ICON_COMMAND(ID_VIEW_FILTER),
        DV_ICON_COMMAND(ID_OPTIONS_LINKVIEWS),
        DV_ICON_COMMAND(ID_VIEW_BOOKMARK),
        DV_ICON_COMMAND(ID_VIEW_PREVIOUS_BOOKMARK),
        DV_ICON_COMMAND(ID_VIEW_NEXT_BOOKMARK),
        DV_ICON_COMMAND(ID_VIEW_CLEAR_BOOKMARKS),
    };
    return commands;
}

#undef DV_ICON_COMMAND

// nullptr when the command has no icon file.
inline const wchar_t* IconNameForCommand(UINT id)
{
    for (const auto& command : GetIconCommands())
    {
        if (command.id == id)
        {
            return command.name;
        }
    }
    return nullptr;
}

} // namespace debugviewpp
} // namespace fusion