// application/DebugViewpp/SingleInstance.h
#pragma once
#include <windows.h>

namespace fusion {
namespace debugviewpp {

// Held for the lifetime of the first instance; a second launch sees
// ERROR_ALREADY_EXISTS from CreateMutexW on this same name.
inline constexpr wchar_t kSingleInstanceMutexName[] = L"Local\\DebugViewPP_SingleInstance";

// RegisterWindowMessage is atom-based and identical across processes for the same
// name, unlike a WM_APP+n value (ThemeMessages.h) — required here since the message
// must reach another process's top-level window via HWND_BROADCAST.
inline UINT GetActivateInstanceMessage()
{
    static const UINT msg = ::RegisterWindowMessageW(L"DebugViewPP_ActivateInstance");
    return msg;
}

} // namespace debugviewpp
} // namespace fusion
