// application/DebugViewpp/ComboAnimation.h
#pragma once
#include <csignal>
#include <cstdlib>
#include <exception>
#include <windows.h>

namespace fusion {
namespace debugviewpp {

// The open animation of the combo boxes is a setting of the system, shared by every program of the session. It is turned off only while a
// list is open, and only if it was on: when the user has turned it off, it is never touched. It is turned on again when the list closes,
// and if the program ends in any other way (exit, crash, std::terminate, abort).
//
// What no handler can catch (the process is killed, power is lost, a fast fail): while the animation is off, the registry holds the id of the
// process that turned it off (RegistryValue). RecoverAfterAbnormalExit, called when the program starts, turns the animation on again when that
// process is gone.
class ComboAnimation
{
public:
    // true when the animation is off because of us: the list has to do its own
    static bool Disable()
    {
        if (!s_off)
        {
            BOOL on = FALSE;
            if (!::SystemParametersInfoW(SPI_GETCOMBOBOXANIMATION, 0, &on, 0) || !on)
                return false;
            Hook();
            s_off = true;
            const DWORD pid = ::GetCurrentProcessId();
            ::RegSetKeyValueW(HKEY_CURRENT_USER, RegistryKey, RegistryValue, REG_DWORD, &pid, sizeof(pid));
            ::SystemParametersInfoW(SPI_SETCOMBOBOXANIMATION, 0, reinterpret_cast<PVOID>(FALSE), 0);
        }
        return true;
    }

    static void Restore()
    {
        if (!s_off)
            return;
        s_off = false;
        ::SystemParametersInfoW(SPI_SETCOMBOBOXANIMATION, 0, reinterpret_cast<PVOID>(TRUE), 0);
        ::RegDeleteKeyValueW(HKEY_CURRENT_USER, RegistryKey, RegistryValue);
    }

    // The previous run of the program (or of another instance that is gone) ended with the animation off: it is turned on again. Safe to call
    // more than once, and while another instance is running (it is left alone as long as the process that turned the animation off is there).
    static void RecoverAfterAbnormalExit()
    {
        DWORD pid = 0;
        DWORD size = sizeof(pid);
        if (::RegGetValueW(HKEY_CURRENT_USER, RegistryKey, RegistryValue, RRF_RT_REG_DWORD, nullptr, &pid, &size) != ERROR_SUCCESS)
            return;
        if (pid == ::GetCurrentProcessId() ? s_off : IsRunning(pid)) // ours and in use, or another instance that is still there
            return;
        ::SystemParametersInfoW(SPI_SETCOMBOBOXANIMATION, 0, reinterpret_cast<PVOID>(TRUE), 0);
        ::RegDeleteKeyValueW(HKEY_CURRENT_USER, RegistryKey, RegistryValue);
        s_off = false;
    }

private:
    static constexpr const wchar_t* RegistryKey = L"Software\\Cobalt Fusion\\DebugView++";
    static constexpr const wchar_t* RegistryValue = L"ComboAnimationOffBy";

    static bool IsRunning(DWORD pid)
    {
        HANDLE process = ::OpenProcess(SYNCHRONIZE, FALSE, pid);
        if (process == nullptr)
            return ::GetLastError() == ERROR_ACCESS_DENIED; // there, but not ours to open
        const bool running = ::WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
        ::CloseHandle(process);
        return running;
    }

    static void Hook()
    {
        if (s_hooked)
            return;
        s_hooked = true;
        s_previousFilter = ::SetUnhandledExceptionFilter(OnCrash);
        s_previousTerminate = std::set_terminate(OnTerminate);
        std::signal(SIGABRT, OnAbort);
        std::atexit(Restore);
    }

    static LONG WINAPI OnCrash(EXCEPTION_POINTERS* exception)
    {
        Restore();
        return s_previousFilter != nullptr ? s_previousFilter(exception) : EXCEPTION_CONTINUE_SEARCH;
    }

    static void OnTerminate()
    {
        Restore();
        if (s_previousTerminate != nullptr)
            s_previousTerminate();
        std::abort();
    }

    // abort() called directly (the CRT after a failed assert or an invalid argument, for instance)
    static void OnAbort(int)
    {
        Restore();
        std::signal(SIGABRT, SIG_DFL);
        std::raise(SIGABRT);
    }

    inline static bool s_off = false;
    inline static bool s_hooked = false;
    inline static LPTOP_LEVEL_EXCEPTION_FILTER s_previousFilter = nullptr;
    inline static std::terminate_handler s_previousTerminate = nullptr;
};

} // namespace debugviewpp
} // namespace fusion
