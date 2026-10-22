// application/DebugViewpp/ThemeWindowRegistry.h
#pragma once
#include <windows.h>
#include <algorithm>
#include <vector>

namespace fusion {
namespace debugviewpp {

// The windows (dialogs) that follow a theme change. A window that no longer exists is dropped when the list is read.
class ThemeWindowRegistry
{
public:
    using IsAliveFn = bool (*)(HWND);

    explicit ThemeWindowRegistry(IsAliveFn isAlive = &DefaultIsAlive) :
        m_isAlive(isAlive)
    {
    }

    void Add(HWND hwnd)
    {
        if (std::find(m_windows.begin(), m_windows.end(), hwnd) == m_windows.end())
        {
            m_windows.push_back(hwnd);
        }
    }

    void Remove(HWND hwnd)
    {
        m_windows.erase(std::remove(m_windows.begin(), m_windows.end(), hwnd), m_windows.end());
    }

    std::vector<HWND> Snapshot()
    {
        m_windows.erase(std::remove_if(m_windows.begin(), m_windows.end(), [this](HWND hwnd) { return !m_isAlive(hwnd); }), m_windows.end());
        return m_windows;
    }

    size_t Size() const
    {
        return m_windows.size();
    }

private:
    static bool DefaultIsAlive(HWND hwnd)
    {
        return ::IsWindow(hwnd) != FALSE;
    }

    IsAliveFn m_isAlive;
    std::vector<HWND> m_windows;
};

} // namespace debugviewpp
} // namespace fusion
