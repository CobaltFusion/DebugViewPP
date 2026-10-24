// application/DebugViewpp/FileDialogs.h
#pragma once
#include "atleverything.h"
#include <shobjidl.h>
#include <filesystem>
#include <string>
#include <vector>
#include "FileDialogFilter.h"

namespace fusion {
namespace debugviewpp {

// The open and save dialogs of the application: the common item dialogs (IFileDialog), that follow the dark theme of the process,
// instead of the CFileDialog of WTL (GetOpenFileName), that stays light.
struct FileDialogOptions
{
    const wchar_t* title = nullptr;
    const wchar_t* filter = nullptr;           // the OPENFILENAME format: "Name\0*.ext\0...\0\0"
    const wchar_t* defaultExtension = nullptr; // with or without the leading dot
    std::wstring initialPath;                  // a file name, or a path: its folder is where the dialog opens
};

struct FileDialogResult
{
    std::wstring path;      // empty when the dialog was cancelled or could not be shown
    bool keepOpen = false;  // the state of the check box (see keepOpenLabel)
};

// keepOpenLabel: a check box with this label is added to the dialog (open dialog), its state is returned in keepOpen.
inline FileDialogResult ShowFileDialog(bool save, HWND owner, const FileDialogOptions& options, const wchar_t* keepOpenLabel = nullptr)
{
    FileDialogResult result;
    CComPtr<IFileDialog> dialog;
    if (FAILED(dialog.CoCreateInstance(save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog)))
        return result;

    DWORD flags = 0;
    dialog->GetOptions(&flags);
    flags |= FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | (save ? FOS_OVERWRITEPROMPT : FOS_FILEMUSTEXIST);
    dialog->SetOptions(flags);

    if (options.title != nullptr)
        dialog->SetTitle(options.title);

    const auto entries = ParseFilterString(options.filter); // keeps the strings alive during Show
    std::vector<COMDLG_FILTERSPEC> specs;
    specs.reserve(entries.size());
    for (const auto& entry : entries)
        specs.push_back({entry.name.c_str(), entry.pattern.c_str()});
    if (!specs.empty())
    {
        dialog->SetFileTypes(static_cast<UINT>(specs.size()), specs.data());
        dialog->SetFileTypeIndex(1);
    }

    if (options.defaultExtension != nullptr)
        dialog->SetDefaultExtension(options.defaultExtension[0] == L'.' ? options.defaultExtension + 1 : options.defaultExtension);

    if (!options.initialPath.empty())
    {
        const std::filesystem::path initial(options.initialPath);
        std::error_code ec;
        if (initial.has_parent_path() && std::filesystem::is_directory(initial.parent_path(), ec))
        {
            CComPtr<IShellItem> folder;
            if (SUCCEEDED(::SHCreateItemFromParsingName(initial.parent_path().c_str(), nullptr, IID_PPV_ARGS(&folder))))
                dialog->SetFolder(folder);
        }
        if (initial.has_filename())
            dialog->SetFileName(initial.filename().c_str());
    }

    constexpr DWORD keepOpenId = 1000;
    CComQIPtr<IFileDialogCustomize> custom(dialog);
    if (keepOpenLabel != nullptr && custom)
        custom->AddCheckButton(keepOpenId, keepOpenLabel, FALSE);

    if (FAILED(dialog->Show(owner))) // also when cancelled (HRESULT_FROM_WIN32(ERROR_CANCELLED))
        return result;

    CComPtr<IShellItem> item;
    if (FAILED(dialog->GetResult(&item)))
        return result;
    PWSTR path = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
    {
        result.path = path;
        ::CoTaskMemFree(path);
    }
    if (keepOpenLabel != nullptr && custom)
    {
        BOOL checked = FALSE;
        custom->GetCheckButtonState(keepOpenId, &checked);
        result.keepOpen = checked != FALSE;
    }
    return result;
}

inline std::wstring OpenFileName(HWND owner, const FileDialogOptions& options)
{
    return ShowFileDialog(false, owner, options).path;
}

inline std::wstring SaveFileName(HWND owner, const FileDialogOptions& options)
{
    return ShowFileDialog(true, owner, options).path;
}

} // namespace debugviewpp
} // namespace fusion
