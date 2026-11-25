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

// A command and the base name of its icon file in an icon set (without the ".ico" extension).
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

// The other commands of the menus (menu bar and context menus), optional in an icon set: their icon file is only used when
// it exists. Excluded on purpose: the theme and icon set items (ID_OPTIONS_THEME_*, ID_ICONSET_*). A test checks this list
// against the MENUITEMs of DebugView++.rc.
inline const std::vector<IconCommand>& GetMenuIconCommands()
{
    static const std::vector<IconCommand> commands = {
        DV_ICON_COMMAND(ID_FILE_NEWVIEW),
        DV_ICON_COMMAND(ID_VIEW_DUPLICATE),
        DV_ICON_COMMAND(ID_FILE_RUN),
        DV_ICON_COMMAND(ID_FILE_SAVE_VIEW_SELECTION),
        DV_ICON_COMMAND(ID_FILE_SAVE_VIEW),
        DV_ICON_COMMAND(ID_FILE_LOAD_CONFIGURATION),
        DV_ICON_COMMAND(ID_FILE_SAVE_CONFIGURATION),
        DV_ICON_COMMAND(ID_APP_EXIT),
        DV_ICON_COMMAND(ID_LOG_CROP),
        DV_ICON_COMMAND(ID_LOG_GLOBAL),
        DV_ICON_COMMAND(ID_LOG_KERNEL),
        DV_ICON_COMMAND(ID_LOG_KERNEL_VERBOSE),
        DV_ICON_COMMAND(ID_LOG_KERNEL_PASSTHROUGH),
        DV_ICON_COMMAND(ID_LOG_DEBUGVIEW_AGENT),
        DV_ICON_COMMAND(ID_LOG_SOURCES),
        DV_ICON_COMMAND(ID_LOG_HISTORY),
        DV_ICON_COMMAND(ID_VIEW_CLEAR),
        DV_ICON_COMMAND(ID_VIEW_RESET),
        DV_ICON_COMMAND(ID_VIEW_RESET_TO_LINE),
        DV_ICON_COMMAND(ID_VIEW_SELECTALL),
        DV_ICON_COMMAND(ID_VIEW_SCROLL_STOP),
        DV_ICON_COMMAND(ID_VIEW_PROCESSCOLORS),
        DV_ICON_COMMAND(ID_VIEW_FILTER_UNDO),
        DV_ICON_COMMAND(ID_VIEW_FILTER_REDO),
        DV_ICON_COMMAND(ID_OPTIONS_AUTONEWLINE),
        DV_ICON_COMMAND(ID_OPTIONS_PROCESS_PREFIX),
        DV_ICON_COMMAND(ID_OPTIONS_ALWAYSONTOP),
        DV_ICON_COMMAND(ID_OPTIONS_HIDE),
        DV_ICON_COMMAND(ID_HELP_WHATSNEW),
        DV_ICON_COMMAND(ID_APP_ABOUT),
        DV_ICON_COMMAND(ID_VIEW_CLOSE),
        DV_ICON_COMMAND(ID_VIEW_EXCLUDE_LINES),
        DV_ICON_COMMAND(ID_VIEW_FIND),
        DV_ICON_COMMAND(ID_VIEW_COPY_MESSAGES),
        DV_ICON_COMMAND(ID_VIEW_FIND_NEXT),
        DV_ICON_COMMAND(ID_VIEW_FIND_PREVIOUS),
        DV_ICON_COMMAND(ID_VIEW_PROCESS_HIGHLIGHT),
        DV_ICON_COMMAND(ID_VIEW_PROCESS_INCLUDE),
        DV_ICON_COMMAND(ID_VIEW_PROCESS_EXCLUDE),
        DV_ICON_COMMAND(ID_VIEW_PROCESS_TRACK),
        DV_ICON_COMMAND(ID_VIEW_PROCESS_ONCE),
        DV_ICON_COMMAND(ID_VIEW_PROCESS_KILL),
        DV_ICON_COMMAND(ID_VIEW_FILTER_HIGHLIGHT),
        DV_ICON_COMMAND(ID_VIEW_FILTER_INCLUDE),
        DV_ICON_COMMAND(ID_VIEW_FILTER_EXCLUDE),
        DV_ICON_COMMAND(ID_VIEW_FILTER_CLEAR),
        DV_ICON_COMMAND(ID_VIEW_FILTER_TOKEN),
        DV_ICON_COMMAND(ID_VIEW_COLUMN_LINE),
        DV_ICON_COMMAND(ID_VIEW_COLUMN_DATE),
        DV_ICON_COMMAND(ID_VIEW_COLUMN_TIME),
        DV_ICON_COMMAND(ID_VIEW_COLUMN_PID),
        DV_ICON_COMMAND(ID_VIEW_COLUMN_PROCESS),
    };
    return commands;
}

#undef DV_ICON_COMMAND

// The application icon (window, taskbar, tray): not a command, optional in an icon set and in the res directory next to the exe
// (then in the one of the user profile). Without a file the embedded icon is used.
inline constexpr const wchar_t* kApplicationIconName = L"IDR_MAINFRAME";

// nullptr when the command has no icon file.
inline const wchar_t* IconNameForCommand(UINT id)
{
    for (const auto* list : {&GetIconCommands(), &GetMenuIconCommands()})
    {
        for (const auto& command : *list)
        {
            if (command.id == id)
            {
                return command.name;
            }
        }
    }
    return nullptr;
}
} // namespace debugviewpp
} // namespace fusion