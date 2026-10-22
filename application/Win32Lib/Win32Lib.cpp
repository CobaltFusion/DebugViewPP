// (C) Copyright Gert-Jan de Vos and Jan Wilmans 2013.
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE_1_0.txt or copy at
// http://www.boost.org/LICENSE_1_0.txt)

#include "Win32/Win32Lib.h"

#include <vector>
#include <cassert>
#include <iostream>
#include <shellapi.h>
#include <io.h>
#include <fcntl.h>
#include "comdef.h"
#include <clocale>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include <cstdint>

#ifdef DACL_MODIFY
#include <AccCtrl.h>
#endif

#pragma comment(lib, "advapi32.lib") // SetPrivilege
#pragma comment(lib, "comctl32.lib") // ImageList_*

namespace fusion {
namespace Win32 {

void LocalAllocDeleter::operator()(pointer p) const
{
    if (p != nullptr)
    {
        LocalFree(p);
    }
}

void GlobalAllocDeleter::operator()(pointer p) const
{
    if (p != nullptr)
    {
        GlobalFree(p);
    }
}

void HandleDeleter::operator()(pointer p) const
{
    if (p != nullptr && p != INVALID_HANDLE_VALUE)
    {
        CloseHandle(p);
    }
}

void ChangeNotificationHandleDeleter::operator()(pointer p) const
{
    if (p != nullptr && p != INVALID_HANDLE_VALUE)
    {
        FindCloseChangeNotification(p);
    }
}

GdiObjectSelection::GdiObjectSelection(HDC hdc, HGDIOBJ hObject) :
    m_hdc(hdc),
    m_hObject(SelectObject(hdc, hObject))
{
    if (m_hObject == nullptr)
    {
        ThrowLastError("SelectObject");
    }
}

GdiObjectSelection::~GdiObjectSelection()
{
    SelectObject(m_hdc, m_hObject);
}

ScopedTextColor::ScopedTextColor(HDC hdc, COLORREF color) :
    m_hdc(hdc),
    m_color(::SetTextColor(hdc, color))
{
    if (m_color == CLR_INVALID)
    {
        ThrowLastError("SetTextColor");
    }
}

ScopedTextColor::~ScopedTextColor()
{
    ::SetTextColor(m_hdc, m_color);
}

ScopedBkColor::ScopedBkColor(HDC hdc, COLORREF color) :
    m_hdc(hdc),
    m_color(::SetBkColor(hdc, color))
{
    if (m_color == CLR_INVALID)
    {
        ThrowLastError("SetBkColor");
    }
}

ScopedBkColor::~ScopedBkColor()
{
    ::SetBkColor(m_hdc, m_color);
}

ScopedTextAlign::ScopedTextAlign(HDC hdc, UINT align) :
    m_hdc(hdc),
    m_align(::SetTextAlign(hdc, align))
{
    if (m_align == GDI_ERROR)
    {
        ThrowLastError("SetTextAlign");
    }
}

ScopedTextAlign::~ScopedTextAlign()
{
    ::SetTextAlign(m_hdc, m_align);
}

std::wstring MultiByteToWideChar(std::string_view str)
{
    str = StripUtf8Bom(str);

    if (str.empty())
    {
        return {};
    }

    int utf8_len = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str.data(), static_cast<int>(str.size()), nullptr, 0);
    if (utf8_len > 0)
    {
        std::wstring wstr(utf8_len, L'\0');
        ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, str.data(), static_cast<int>(str.size()), wstr.data(), utf8_len);
        return wstr;
    }

    int acp_len = ::MultiByteToWideChar(CP_ACP, 0, str.data(), static_cast<int>(str.size()), nullptr, 0);
    if (acp_len > 0)
    {
        std::wstring wstr(acp_len, L'\0');
        ::MultiByteToWideChar(CP_ACP, 0, str.data(), static_cast<int>(str.size()), wstr.data(), acp_len);
        return wstr;
    }

    return {};
}

std::wstring MultiByteToWideChar_std(std::string_view str) // supposedly more reliable, but not working.
{
    std::setlocale(LC_ALL, "");
    std::wstring ws(2 * str.size(), L'\0');
    ws.resize(std::mbstowcs(&ws[0], str.data(), str.size())); // Shrink to fit.
    return ws;
}

std::string WideCharToMultiByte(std::wstring_view str)
{
    if (str.empty())
    {
        return {};
    }

    int len = ::WideCharToMultiByte(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), nullptr, 0, nullptr, nullptr);
    if (len > 0)
    {
        std::string res(len, '\0');
        ::WideCharToMultiByte(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), res.data(), len, nullptr, nullptr);
        return res;
    }

    return {};
}

Win32Error::Win32Error(DWORD error, const std::string& what) :
    std::system_error(error, std::system_category(), what)
{
}

void ThrowWin32Error(DWORD error, const std::string& what)
{
    throw Win32Error(error, what);
}

void ThrowLastError(const std::string& what)
{
    ThrowWin32Error(GetLastError(), what);
}

void ThrowLastError(const std::wstring& what)
{
    ThrowLastError(WideCharToMultiByte(what));
}

SYSTEMTIME GetSystemTime()
{
    SYSTEMTIME st;
    ::GetSystemTime(&st);
    return st;
}

SYSTEMTIME GetLocalTime()
{
    SYSTEMTIME st;
    ::GetLocalTime(&st);
    return st;
}

FILETIME GetSystemTimeAsFileTime()
{
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    return ft;
}

void ThrowIfZero(const FILETIME& ft)
{
    // zero'd FILETIME conversions will fail in UTC-n, now they will always fail.
    if (ft.dwHighDateTime == 0 && ft.dwLowDateTime == 0)
    {
        throw std::exception("FILETIME == 0!");
    }
}

FILETIME FileTimeToLocalFileTime(const FILETIME& ft)
{
    ThrowIfZero(ft);
    FILETIME ftLocal;
    if (::FileTimeToLocalFileTime(&ft, &ftLocal) == 0)
    {
        ThrowLastError("FileTimeToLocalFileTime");
    }
    return ftLocal;
}

FILETIME LocalFileTimeToFileTime(const FILETIME& ftLocal)
{
    ThrowIfZero(ftLocal);
    FILETIME ft;
    if (::LocalFileTimeToFileTime(&ftLocal, &ft) == 0)
    {
        ThrowLastError("LocalFileTimeToFileTime");
    }
    return ft;
}

SYSTEMTIME FileTimeToSystemTime(const FILETIME& ft)
{
    ThrowIfZero(ft);
    SYSTEMTIME st;
    if (::FileTimeToSystemTime(&ft, &st) == 0)
    {
        ThrowLastError("FileTimeToSystemTime");
    }
    return st;
}

FILETIME SystemTimeToFileTime(const SYSTEMTIME& st)
{
    FILETIME ft;
    if (::SystemTimeToFileTime(&st, &ft) == 0)
    {
        ThrowLastError("SystemTimeToFileTime");
    }
    return ft;
}

Handle CreateFileMapping(HANDLE hFile, const SECURITY_ATTRIBUTES* pAttributes, DWORD protect, DWORD maximumSizeHigh, DWORD maximumSizeLow, const wchar_t* pName)
{
    Handle hMap(::CreateFileMappingW(hFile, const_cast<SECURITY_ATTRIBUTES*>(pAttributes), protect, maximumSizeHigh, maximumSizeLow, pName));
    if (!hMap)
    {
        ThrowLastError("CreateFileMapping");
    }

    return hMap;
}

Handle OpenProcess(DWORD dwDesiredAccess, BOOL bInheritHandle, DWORD dwProcessId)
{
    Handle hProcessHandle(::OpenProcess(dwDesiredAccess, bInheritHandle, dwProcessId));
    if (!hProcessHandle)
    {
        ThrowLastError(L"OpenProcess");
    }

    return hProcessHandle;
}

Handle CreateEvent(const SECURITY_ATTRIBUTES* pEventAttributes, bool manualReset, bool initialState, const wchar_t* pName)
{
    Handle hEvent(::CreateEventW(const_cast<SECURITY_ATTRIBUTES*>(pEventAttributes), static_cast<BOOL>(manualReset), static_cast<BOOL>(initialState), pName));
    if (!hEvent)
    {
        ThrowLastError("CreateEvent");
    }

    return hEvent;
}

void SetEvent(Handle& hEvent)
{
    SetEvent(hEvent.get());
}

void SetEvent(HANDLE hEvent)
{
    if (::SetEvent(hEvent) == 0)
    {
        ThrowLastError("SetEvent");
    }
}

Handle CreateMutex(const SECURITY_ATTRIBUTES* pMutexAttributes, bool initialOwner, const wchar_t* pName)
{
    Handle hMutex(::CreateMutexW(const_cast<SECURITY_ATTRIBUTES*>(pMutexAttributes), static_cast<BOOL>(initialOwner), pName));
    if (!hMutex)
    {
        ThrowLastError("CreateMutex");
    }

    return hMutex;
}

void SetSecurityInfo(HANDLE hObject, SE_OBJECT_TYPE ObjectType, SECURITY_INFORMATION SecurityInfo, const PSID psidOwner, const PSID psidGroup, const PACL pDacl, const PACL pSacl)
{
    if (::SetSecurityInfo(hObject, ObjectType, SecurityInfo, psidOwner, psidGroup, pDacl, pSacl) != ERROR_SUCCESS)
    {
        ThrowLastError("SetSecurityInfo");
    }
}

#ifdef DACL_MODIFY

// delete DACL at all, so permit Full Access for Everyone
void DeleteObjectDACL(HANDLE hObject)
{
    Win32::SetSecurityInfo(hObject, SE_KERNEL_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, nullptr, nullptr);
}

// add necessary permissions for "Authenticated Users" group (all non-anonymous users)
// and for "All Application Packages", "All Restricted Application Packages" for UWP support
void AdjustObjectDACL(HANDLE hObject)
{
    ACL* pOldDACL;
    SECURITY_DESCRIPTOR* pSD = nullptr;
    GetSecurityInfo(hObject, SE_KERNEL_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &pOldDACL, nullptr, reinterpret_cast<void**>(&pSD));

    PSID pSid = nullptr;
    SID_IDENTIFIER_AUTHORITY authNt = SECURITY_NT_AUTHORITY;
    AllocateAndInitializeSid(&authNt, 1, SECURITY_AUTHENTICATED_USER_RID, 0, 0, 0, 0, 0, 0, 0, &pSid);

    PSID pAnyPackageSid = nullptr;
    SID_IDENTIFIER_AUTHORITY SIDAuthAppPackage = SECURITY_APP_PACKAGE_AUTHORITY;
    AllocateAndInitializeSid(&SIDAuthAppPackage, SECURITY_BUILTIN_APP_PACKAGE_RID_COUNT,
        SECURITY_APP_PACKAGE_BASE_RID, SECURITY_BUILTIN_PACKAGE_ANY_PACKAGE,
        0, 0, 0, 0, 0, 0,
        &pAnyPackageSid);

    PSID pAnyRestrictedPackageSid = nullptr;
    AllocateAndInitializeSid(&SIDAuthAppPackage, SECURITY_BUILTIN_APP_PACKAGE_RID_COUNT,
        SECURITY_APP_PACKAGE_BASE_RID, SECURITY_BUILTIN_PACKAGE_ANY_RESTRICTED_PACKAGE,
        0, 0, 0, 0, 0, 0,
        &pAnyRestrictedPackageSid);

    EXPLICIT_ACCESS ea[3] = {};
    for (auto& item : ea)
    {
        item.grfAccessMode = GRANT_ACCESS;
        item.grfAccessPermissions = GENERIC_READ | GENERIC_WRITE | GENERIC_EXECUTE;
        item.grfInheritance = NO_INHERITANCE;
        item.Trustee.TrusteeType = TRUSTEE_IS_GROUP;
        item.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    }

    ea[0].Trustee.ptstrName = static_cast<LPTSTR>(pSid);
    ea[1].Trustee.ptstrName = static_cast<LPTSTR>(pAnyPackageSid);
    ea[2].Trustee.ptstrName = static_cast<LPTSTR>(pAnyRestrictedPackageSid);

    ACL* pNewDACL = nullptr;
    SetEntriesInAcl(std::size(ea), ea, pOldDACL, &pNewDACL);

    Win32::SetSecurityInfo(hObject, SE_KERNEL_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, pNewDACL, nullptr);

    FreeSid(pSid);
    FreeSid(pAnyPackageSid);
    FreeSid(pAnyRestrictedPackageSid);
    LocalFree(pNewDACL);
    LocalFree(pSD);
}

#endif

void WaitForSingleObject(HANDLE hObject)
{
    auto rc = ::WaitForSingleObject(hObject, INFINITE);
    switch (rc)
    {
    case WAIT_OBJECT_0: return;
    case WAIT_FAILED: ThrowLastError("WaitForSingleObject");
    case WAIT_TIMEOUT: assert(!"Unexpected timeout");
    default: throw std::runtime_error("WaitForSingleObject");
    }
}

bool WaitForSingleObject(HANDLE hObject, DWORD milliSeconds)
{
    auto rc = ::WaitForSingleObject(hObject, milliSeconds);
    switch (rc)
    {
    case WAIT_TIMEOUT: return false;
    case WAIT_OBJECT_0: return true;
    case WAIT_FAILED: ThrowLastError("WaitForSingleObject");
    default: throw std::runtime_error("WaitForSingleObject");
    }
}

void WaitForSingleObject(const Handle& hObject)
{
    WaitForSingleObject(hObject.get());
}

bool WaitForSingleObject(const Handle& hObject, DWORD milliSeconds)
{
    return WaitForSingleObject(hObject.get(), milliSeconds);
}

WaitResult::WaitResult(bool signaled, int index) :
    signaled(signaled),
    index(index)
{
}

WaitResult WaitForMultipleObjects(const HANDLE* begin, const HANDLE* end, bool waitAll, DWORD milliSeconds)
{
    size_t count = end - begin;
    auto rc = ::WaitForMultipleObjects(static_cast<DWORD>(count), begin, static_cast<BOOL>(waitAll), milliSeconds);
    if (rc == WAIT_TIMEOUT)
    {
        return WaitResult(false);
    }
    if (rc == WAIT_FAILED)
    {
        ThrowLastError("WaitForMultipleObjects");
    }
    if (rc < WAIT_OBJECT_0 + count)
    {
        return WaitResult(true, rc - WAIT_OBJECT_0);
    }
    {
        throw std::runtime_error("WaitForMultipleObjects");
    }
}

WaitResult WaitForAnyObject(const HANDLE* begin, const HANDLE* end, DWORD milliSeconds)
{
    return WaitForMultipleObjects(begin, end, false, milliSeconds);
}

WaitResult WaitForAllObjects(const HANDLE* begin, const HANDLE* end, DWORD milliSeconds)
{
    return WaitForMultipleObjects(begin, end, true, milliSeconds);
}

bool IsProcessRunning(HANDLE handle)
{
    return (::WaitForSingleObject(handle, 0) == WAIT_TIMEOUT);
}

MutexLock::MutexLock(HANDLE hMutex) :
    m_hMutex(hMutex)
{
    if (hMutex != nullptr)
    {
        WaitForSingleObject(hMutex);
    }
}

MutexLock::~MutexLock()
{
    if (m_hMutex != nullptr)
    {
        ReleaseMutex(m_hMutex);
    }
}

void MutexLock::Release()
{
    if (m_hMutex == nullptr)
    {
        return;
    }

    if (ReleaseMutex(m_hMutex) == 0)
    {
        ThrowLastError("ReleaseMutex");
    }
    m_hMutex = nullptr;
}


MappedViewOfFile::MappedViewOfFile(HANDLE hFileMappingObject, DWORD access, DWORD offsetHigh, DWORD offsetLow, size_t bytesToMap) :
    m_ptr(::MapViewOfFile(hFileMappingObject, access, offsetHigh, offsetLow, bytesToMap))
{
    if (m_ptr == nullptr)
    {
        ThrowLastError("MapViewOfFile");
    }
}

MappedViewOfFile::~MappedViewOfFile()
{
    UnmapViewOfFile(m_ptr);
}

void* MappedViewOfFile::Ptr()
{
    return m_ptr;
}

const void* MappedViewOfFile::Ptr() const
{
    return m_ptr;
}

ScopedCursor::ScopedCursor(HCURSOR hCursor) :
    m_hCursor(::SetCursor(hCursor))
{
}

ScopedCursor::ScopedCursor(ScopedCursor&& sc) noexcept :
    m_hCursor(sc.m_hCursor)
{
    sc.m_hCursor = nullptr;
}

ScopedCursor::~ScopedCursor()
{
    if (m_hCursor != nullptr)
    {
        ::SetCursor(m_hCursor);
    }
}

bool SetPrivilege(HANDLE hToken, const wchar_t* privilege, bool enablePrivilege)
{
    TOKEN_PRIVILEGES tp;
    LUID luid;
    if (!LookupPrivilegeValue(nullptr, privilege, &luid))
    {
        ThrowLastError("LookupPrivilegeValue");
    }

    tp.PrivilegeCount = 1;
    tp.Privileges[0].Luid = luid;
    tp.Privileges[0].Attributes = enablePrivilege ? SE_PRIVILEGE_ENABLED : 0;

    ::SetLastError(ERROR_SUCCESS);
    if (AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr) == 0)
    {
        ThrowLastError("AdjustTokenPrivileges");
    }

    // AdjustTokenPrivileges succeeds when the token does not have the privilege, but then it reports ERROR_NOT_ALL_ASSIGNED
    return ::GetLastError() != ERROR_NOT_ALL_ASSIGNED;
}

UINT GetDpiForWindow(HWND hWnd)
{
    // GetDpiForWindow exists since Windows 10 1607
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    static const auto getDpiForWindow = reinterpret_cast<GetDpiForWindowFn>(::GetProcAddress(::GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
    if (getDpiForWindow != nullptr && hWnd != nullptr)
    {
        const UINT dpi = getDpiForWindow(hWnd);
        if (dpi != 0)
        {
            return dpi;
        }
    }

    HDC hdc = ::GetDC(nullptr);
    const int systemDpi = hdc != nullptr ? ::GetDeviceCaps(hdc, LOGPIXELSX) : 0;
    if (hdc != nullptr)
    {
        ::ReleaseDC(nullptr, hdc);
    }
    return systemDpi > 0 ? static_cast<UINT>(systemDpi) : DefaultDpi;
}

int GetSmallIconSize(UINT dpi)
{
    // GetSystemMetricsForDpi exists since Windows 10 1607
    using GetSystemMetricsForDpiFn = int(WINAPI*)(int, UINT);
    static const auto getSystemMetricsForDpi =
        reinterpret_cast<GetSystemMetricsForDpiFn>(::GetProcAddress(::GetModuleHandleW(L"user32.dll"), "GetSystemMetricsForDpi"));
    const int size = getSystemMetricsForDpi != nullptr ? getSystemMetricsForDpi(SM_CXSMICON, dpi) : ScaleToDpi(::GetSystemMetrics(SM_CXSMICON), dpi);
    return size > 0 ? size : 16;
}

namespace {

HBITMAP CreateTopDownDib32(HDC dc, int width, int height, uint32_t** pixels)
{
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    *pixels = static_cast<uint32_t*>(bits);
    return bitmap;
}

} // namespace

HBITMAP IconToArgbBitmap(HICON icon, int size)
{
    if (icon == nullptr || size <= 0)
        return nullptr;

    HDC dc = CreateCompatibleDC(nullptr);
    uint32_t* pixels = nullptr;
    HBITMAP bitmap = dc != nullptr ? CreateTopDownDib32(dc, size, size, &pixels) : nullptr;
    if (bitmap == nullptr)
    {
        if (dc != nullptr)
            DeleteDC(dc);
        return nullptr;
    }
    const size_t count = static_cast<size_t>(size) * static_cast<size_t>(size);
    HGDIOBJ old = SelectObject(dc, bitmap);
    memset(pixels, 0, count * sizeof(uint32_t));
    DrawIconEx(dc, 0, 0, icon, size, size, 0, nullptr, DI_NORMAL);
    GdiFlush(); // GDI batches its drawing: the pixels of the DIB can only be read after this
    const bool hasAlpha = std::any_of(pixels, pixels + count, [](uint32_t p) { return (p >> 24) != 0; });
    if (!hasAlpha)
    {
        // an icon without alpha channel (an older user .ico of 4, 8 or 24 bits): opaque where its mask says so, the mask is black there
        std::vector<uint32_t> colors(pixels, pixels + count);
        memset(pixels, 0, count * sizeof(uint32_t));
        DrawIconEx(dc, 0, 0, icon, size, size, 0, nullptr, DI_MASK);
        GdiFlush();
        for (size_t i = 0; i < count; ++i)
            pixels[i] = (pixels[i] & 0x00FFFFFF) == 0 ? (colors[i] | 0xFF000000) : 0;
    }
    SelectObject(dc, old);
    DeleteDC(dc);
    return bitmap;
}

HICON MaskedImageToArgbIcon(HIMAGELIST himl, int index, int size)
{
    int cx = 0;
    int cy = 0;
    if (himl == nullptr || size <= 0 || !ImageList_GetIconSize(himl, &cx, &cy) || cx <= 0 || cy <= 0)
        return nullptr;

    HDC dc = CreateCompatibleDC(nullptr);
    uint32_t* onBlack = nullptr;
    uint32_t* onWhite = nullptr;
    HBITMAP bitmapBlack = dc != nullptr ? CreateTopDownDib32(dc, cx, cy, &onBlack) : nullptr;
    HBITMAP bitmapWhite = dc != nullptr ? CreateTopDownDib32(dc, cx, cy, &onWhite) : nullptr;
    HICON icon = nullptr;
    if (bitmapBlack != nullptr && bitmapWhite != nullptr)
    {
        const size_t count = static_cast<size_t>(cx) * static_cast<size_t>(cy);
        // The mask is not readable directly: draw the image over black, then over white. A pixel that differs is transparent.
        HGDIOBJ old = SelectObject(dc, bitmapBlack);
        memset(onBlack, 0, count * sizeof(uint32_t));
        ImageList_Draw(himl, index, dc, 0, 0, ILD_NORMAL);
        SelectObject(dc, bitmapWhite);
        memset(onWhite, 0xFF, count * sizeof(uint32_t));
        ImageList_Draw(himl, index, dc, 0, 0, ILD_NORMAL);
        GdiFlush();
        SelectObject(dc, old);

        // premultiplied float source (alpha is 0 or 1), then bilinear resampling, then straight alpha for the icon
        struct Pixel
        {
            float a, r, g, b;
        };
        std::vector<Pixel> source(count);
        for (size_t i = 0; i < count; ++i)
        {
            const bool opaque = (onBlack[i] & 0x00FFFFFF) == (onWhite[i] & 0x00FFFFFF);
            const uint32_t p = onBlack[i];
            source[i] = opaque ? Pixel{1.0f, static_cast<float>((p >> 16) & 0xFF), static_cast<float>((p >> 8) & 0xFF), static_cast<float>(p & 0xFF)}
                               : Pixel{0.0f, 0.0f, 0.0f, 0.0f};
        }

        uint32_t* target = nullptr;
        HBITMAP color = CreateTopDownDib32(dc, size, size, &target);
        std::vector<BYTE> maskBits(static_cast<size_t>((size + 15) / 16) * 2 * static_cast<size_t>(size), 0);
        HBITMAP mask = CreateBitmap(size, size, 1, 1, maskBits.data());
        if (color != nullptr && mask != nullptr)
        {
            for (int y = 0; y < size; ++y)
            {
                const float sy = (static_cast<float>(y) + 0.5f) * static_cast<float>(cy) / static_cast<float>(size) - 0.5f;
                const int y0 = static_cast<int>(std::floor(sy));
                const float fy = sy - static_cast<float>(y0);
                for (int x = 0; x < size; ++x)
                {
                    const float sx = (static_cast<float>(x) + 0.5f) * static_cast<float>(cx) / static_cast<float>(size) - 0.5f;
                    const int x0 = static_cast<int>(std::floor(sx));
                    const float fx = sx - static_cast<float>(x0);
                    Pixel sum = {};
                    for (int j = 0; j < 2; ++j)
                    {
                        for (int i = 0; i < 2; ++i)
                        {
                            const int px = std::clamp(x0 + i, 0, cx - 1);
                            const int py = std::clamp(y0 + j, 0, cy - 1);
                            const float w = (i != 0 ? fx : 1.0f - fx) * (j != 0 ? fy : 1.0f - fy);
                            const Pixel& s = source[static_cast<size_t>(py) * static_cast<size_t>(cx) + static_cast<size_t>(px)];
                            sum.a += w * s.a;
                            sum.r += w * s.r * s.a;
                            sum.g += w * s.g * s.a;
                            sum.b += w * s.b * s.a;
                        }
                    }
                    uint32_t out = 0;
                    if (sum.a > 0.0f)
                    {
                        auto channel = [&](float v) { return static_cast<uint32_t>(std::clamp(v / sum.a + 0.5f, 0.0f, 255.0f)); };
                        const uint32_t alpha = static_cast<uint32_t>(std::clamp(sum.a * 255.0f + 0.5f, 0.0f, 255.0f));
                        out = (alpha << 24) | (channel(sum.r) << 16) | (channel(sum.g) << 8) | channel(sum.b);
                    }
                    target[static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)] = out;
                }
            }
            ICONINFO info = {};
            info.fIcon = TRUE;
            info.hbmColor = color;
            info.hbmMask = mask;
            icon = CreateIconIndirect(&info);
        }
        if (color != nullptr)
            DeleteObject(color);
        if (mask != nullptr)
            DeleteObject(mask);
    }
    if (bitmapBlack != nullptr)
        DeleteObject(bitmapBlack);
    if (bitmapWhite != nullptr)
        DeleteObject(bitmapWhite);
    if (dc != nullptr)
        DeleteDC(dc);
    return icon;
}

int ScaleToDpi(int pixelsAt96Dpi, UINT dpi)
{
    return ::MulDiv(pixelsAt96Dpi, static_cast<int>(dpi), static_cast<int>(DefaultDpi));
}

int ScaleBetweenDpi(int pixels, UINT fromDpi, UINT toDpi)
{
    return fromDpi == 0 ? pixels : ::MulDiv(pixels, static_cast<int>(toDpi), static_cast<int>(fromDpi));
}

RECT ScaleRectBetweenDpi(const RECT& rect, UINT fromDpi, UINT toDpi)
{
    return {ScaleBetweenDpi(rect.left, fromDpi, toDpi), ScaleBetweenDpi(rect.top, fromDpi, toDpi), ScaleBetweenDpi(rect.right, fromDpi, toDpi),
        ScaleBetweenDpi(rect.bottom, fromDpi, toDpi)};
}

namespace {

// SystemParametersInfoForDpi exists since Windows 10 1607; before, the values of the system DPI are scaled to dpi
bool SystemParametersForDpi(UINT action, UINT size, void* data, UINT dpi)
{
    using SystemParametersInfoForDpiFn = BOOL(WINAPI*)(UINT, UINT, PVOID, UINT, UINT);
    static const auto systemParametersInfoForDpi =
        reinterpret_cast<SystemParametersInfoForDpiFn>(::GetProcAddress(::GetModuleHandleW(L"user32.dll"), "SystemParametersInfoForDpi"));
    if (systemParametersInfoForDpi != nullptr)
        return systemParametersInfoForDpi(action, size, data, 0, dpi) != FALSE;
    return ::SystemParametersInfoW(action, size, data, 0) != FALSE;
}

void ScaleFromSystemDpi(LOGFONTW& font, UINT dpi)
{
    static const UINT systemDpi = GetDpiForWindow(nullptr);
    font.lfHeight = ScaleBetweenDpi(font.lfHeight, systemDpi, dpi);
}

bool HasSystemParametersInfoForDpi()
{
    return ::GetProcAddress(::GetModuleHandleW(L"user32.dll"), "SystemParametersInfoForDpi") != nullptr;
}

} // namespace

bool GetNonClientMetricsForDpi(UINT dpi, NONCLIENTMETRICSW& metrics)
{
    metrics = {};
    metrics.cbSize = sizeof(metrics);
    if (!SystemParametersForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, dpi))
        return false;
    if (!HasSystemParametersInfoForDpi())
    {
        for (LOGFONTW* font : {&metrics.lfCaptionFont, &metrics.lfSmCaptionFont, &metrics.lfMenuFont, &metrics.lfStatusFont, &metrics.lfMessageFont})
            ScaleFromSystemDpi(*font, dpi);
    }
    return true;
}

bool GetIconTitleFontForDpi(UINT dpi, LOGFONTW& font)
{
    font = {};
    if (!SystemParametersForDpi(SPI_GETICONTITLELOGFONT, sizeof(font), &font, dpi))
        return false;
    if (!HasSystemParametersInfoForDpi())
        ScaleFromSystemDpi(font, dpi);
    return true;
}

bool SetPrivilege(const wchar_t* privilege, bool enablePrivilege)
{
    HANDLE handle;
    if (::OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &handle) == 0)
    {
        ThrowLastError("OpenProcessToken");
    }

    Handle hToken(handle);
    return SetPrivilege(hToken.get(), privilege, enablePrivilege);
}

// this retrieves the GetParentProcessId on platforms that support it
DWORD GetParentProcessId()
{
    ULONG_PTR pbi[6];
    ULONG ulSize = 0;
    long(WINAPI * NtQueryInformationProcess)(HANDLE ProcessHandle, ULONG ProcessInformationClass, void* ProcessInformation, ULONG ProcessInformationLength, ULONG* pReturnLength);
    *reinterpret_cast<FARPROC*>(&NtQueryInformationProcess) = GetProcAddress(LoadLibraryA("NTDLL.DLL"), "NtQueryInformationProcess");
    if ((NtQueryInformationProcess != nullptr) && NtQueryInformationProcess(GetCurrentProcess(), 0, &pbi, sizeof(pbi), &ulSize) >= 0 && ulSize == sizeof(pbi))
    {
        return static_cast<DWORD>(pbi[5]);
    }
    return static_cast<DWORD>(-1);
}

std::vector<std::wstring> GetCommandLineArguments()
{
    int argc = 0;
    HLocal args(CommandLineToArgvW(GetCommandLineW(), &argc));
    auto argv = static_cast<const wchar_t**>(args.get());
    return std::vector<std::wstring>(argv, argv + argc);
}

DWORD GetExitCodeProcess(HANDLE hProcess)
{
    DWORD exitCode;
    if (::GetExitCodeProcess(hProcess, &exitCode) == 0)
    {
        ThrowLastError("GetExitCodeProcess");
    }
    return exitCode;
}

DWORD GetExitCodeProcess(const Handle& hProcess)
{
    return GetExitCodeProcess(hProcess.get());
}

std::wstring GetWindowText(HWND hWnd)
{
    int length = ::GetWindowTextLengthW(hWnd);
    std::vector<wchar_t> text(length + 1);
    if (::GetWindowTextW(hWnd, text.data(), length + 1) == 0)
    {
        if (auto err = GetLastError())
        {
            throw Win32Error(err, "GetWindowText");
        }
    }
    return std::wstring(text.data(), length);
}

std::wstring GetDlgItemText(HWND hDlg, int idc)
{
    HWND hWnd = ::GetDlgItem(hDlg, idc);
    if (hWnd == nullptr)
    {
        ThrowLastError("GetExitCodeProcess");
    }
    return GetWindowText(hWnd);
}

bool IsGUIThread()
{
    return ::IsGUIThread(FALSE) == TRUE;
}

HFile::HFile(const std::string& filename) :
    m_handle(-1)
{
    if (::_sopen_s(&m_handle, filename.c_str(), _O_RDWR | _O_CREAT, _SH_DENYNO, _S_IREAD | _S_IWRITE) != 0)
    {
        ThrowLastError("_sopen_s");
    }
}

HFile::~HFile()
{
    if (m_handle != -1)
    {
        ::_close(m_handle);
    }
}

size_t HFile::size() const
{
    auto size = ::_filelength(m_handle);
    if (size == -1)
    {
        ThrowLastError("_filelength");
    }
    return size;
}

void HFile::resize(size_t size) const
{
    if (_chsize_s(m_handle, size) != 0)
    {
        ThrowLastError("_chsize");
    }
}

// clang-format off

// SEH (Structured Exception Handling) return codes are in the 0xC000000-0xfffff00 range
std::wstring GetSEHcodeDescription(DWORD code)
{
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:         return L"EXCEPTION_ACCESS_VIOLATION";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:    return L"EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
    case EXCEPTION_BREAKPOINT:               return L"EXCEPTION_BREAKPOINT";
    case EXCEPTION_DATATYPE_MISALIGNMENT:    return L"EXCEPTION_DATATYPE_MISALIGNMENT";
    case EXCEPTION_FLT_DENORMAL_OPERAND:     return L"EXCEPTION_FLT_DENORMAL_OPERAND";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:       return L"EXCEPTION_FLT_DIVIDE_BY_ZERO";
    case EXCEPTION_FLT_INEXACT_RESULT:       return L"EXCEPTION_FLT_INEXACT_RESULT";
    case EXCEPTION_FLT_INVALID_OPERATION:    return L"EXCEPTION_FLT_INVALID_OPERATION";
    case EXCEPTION_FLT_OVERFLOW:             return L"EXCEPTION_FLT_OVERFLOW";
    case EXCEPTION_FLT_STACK_CHECK:          return L"EXCEPTION_FLT_STACK_CHECK";
    case EXCEPTION_FLT_UNDERFLOW:            return L"EXCEPTION_FLT_UNDERFLOW";
    case EXCEPTION_ILLEGAL_INSTRUCTION:      return L"EXCEPTION_ILLEGAL_INSTRUCTION";
    case EXCEPTION_IN_PAGE_ERROR:            return L"EXCEPTION_IN_PAGE_ERROR";
    case EXCEPTION_INT_DIVIDE_BY_ZERO:       return L"EXCEPTION_INT_DIVIDE_BY_ZERO";
    case EXCEPTION_INT_OVERFLOW:             return L"EXCEPTION_INT_OVERFLOW";
    case EXCEPTION_INVALID_DISPOSITION:      return L"EXCEPTION_INVALID_DISPOSITION";
    case EXCEPTION_NONCONTINUABLE_EXCEPTION: return L"EXCEPTION_NONCONTINUABLE_EXCEPTION";
    case EXCEPTION_PRIV_INSTRUCTION:         return L"EXCEPTION_PRIVILEGED_INSTRUCTION";
    case EXCEPTION_SINGLE_STEP:              return L"EXCEPTION_SINGLE_STEP";
    case EXCEPTION_STACK_OVERFLOW:           return L"EXCEPTION_STACK_OVERFLOW";
    case EXCEPTION_GUARD_PAGE:               return L"EXCEPTION_GUARD_PAGE";
    case EXCEPTION_INVALID_HANDLE:           return L"EXCEPTION_INVALID_HANDLE";
    case STATUS_DLL_NOT_FOUND:               return L"EXCEPTION_DLL_NOT_FOUND";
    case STATUS_NO_MEMORY:                   return L"EXCEPTION_NO_MEMORY";
    case STATUS_ORDINAL_NOT_FOUND :          return L"EXCEPTION_ORDINAL_NOT_FOUND";
    case STATUS_ENTRYPOINT_NOT_FOUND:        return L"EXCEPTION_ENTRYPOINT_NOT_FOUND";
    case STATUS_CONTROL_C_EXIT:              return L"EXCEPTION_CONTROL_C_EXIT";
    case STATUS_DLL_INIT_FAILED:             return L"DllMain returned false";
    case STATUS_FLOAT_MULTIPLE_FAULTS:       return L"EXCEPTION_FLOAT_MULTIPLE_FAULTS";
    case STATUS_FLOAT_MULTIPLE_TRAPS:        return L"EXCEPTION_FLOAT_MULTIPLE_TRAPS";
    case STATUS_REG_NAT_CONSUMPTION:         return L"EXCEPTION_REG_NAT_CONSUMPTION";
    case STATUS_STACK_BUFFER_OVERRUN:        return L"EXCEPTION_STACK_BUFFER_OVERRUN";
    case STATUS_INVALID_CRUNTIME_PARAMETER:  return L"EXCEPTION_INVALID_CRUNTIME_PARAMETER";
    case STATUS_ASSERTION_FAILURE:           return L"EXCEPTION_ASSERTION_FAILURE";
    case DBG_EXCEPTION_HANDLED:              return L"DBG_EXCEPTION_HANDLED";
    case DBG_CONTINUE:                       return L"DBG_CONTINUE";
    case STATUS_SEGMENT_NOTIFICATION:        return L"STATUS_SEGMENT_NOTIFICATION";
    case DBG_TERMINATE_THREAD:               return L"DBG_TERMINATE_THREAD";
    case DBG_TERMINATE_PROCESS:              return L"DBG_TERMINATE_PROCESS";
    case DBG_CONTROL_C:                      return L"DBG_CONTROL_C";
    case DBG_PRINTEXCEPTION_C:               return L"DBG_PRINTEXCEPTION_C";
    case DBG_RIPEXCEPTION:                   return L"DBG_RIPEXCEPTION";
    case DBG_CONTROL_BREAK:                  return L"DBG_CONTROL_BREAK";
    case DBG_COMMAND_EXCEPTION:              return L"DBG_COMMAND_EXCEPTION";

    // undocumented? but regularly seen codes
    case 0xC0000022:                         return L"executable or one of the dependant dlls do not have execute rights";
    default: return L"UNKNOWN EXCEPTION";
    }
}

// RESULT return codes are in the 0x8000000-0xbffffff range
std::wstring GetHresultName(HRESULT hr)
{
    switch (hr) {
    case E_FAIL:            return L"E_FAIL";
    case E_ACCESSDENIED:    return L"E_ACCESSDENIED";
    case E_ABORT:           return L"E_ABORT";
    case E_NOTIMPL:         return L"E_NOTIMPL";
    case E_OUTOFMEMORY:     return L"E_OUTOFMEMORY";
    case E_INVALIDARG:      return L"E_INVALIDARG";
    case E_NOINTERFACE:     return L"E_NOINTERFACE";
    case E_POINTER:         return L"E_POINTER";
    case E_HANDLE:          return L"E_HANDLE";
    case E_UNEXPECTED:      return L"E_UNEXPECTED";
    default: break;
    }
    return L"";
}

// clang-format on

std::wstring GetHresultMessage(HRESULT hr)
{
    _com_error err(hr);
    return err.ErrorMessage();
}

std::wstring GetHresultDescription(HRESULT hr)
{
    auto msg = GetHresultMessage(hr);
    auto name = GetHresultName(hr);
    if (name.empty())
    {
        return msg;
    }
    return name + L", " + msg;
}

JobObject::JobObject() :
    m_jobHandle(::CreateJobObject(nullptr, nullptr))
{
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli = {};

    jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (0 == ::SetInformationJobObject(m_jobHandle.get(), JobObjectExtendedLimitInformation, &jeli, sizeof(jeli)))
    {
        ThrowLastError("SetInformationJobObject");
    }
}

HANDLE JobObject::get() const
{
    return m_jobHandle.get();
}

void JobObject::AddProcessById(DWORD pid) const
{
    Handle processHandle(OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid));
    ::AssignProcessToJobObject(m_jobHandle.get(), processHandle.get());
}

void JobObject::AddProcessByHandle(HANDLE processHandle) const
{
    ::AssignProcessToJobObject(m_jobHandle.get(), processHandle);
}

Handle DuplicateHandle(HANDLE handle)
{
    HANDLE result;
    ::DuplicateHandle(GetCurrentProcess(), handle, GetCurrentProcess(), &result, 0, FALSE, DUPLICATE_SAME_ACCESS);
    return Handle(result);
}

} // namespace Win32

bool operator==(const FILETIME& ft1, const FILETIME& ft2)
{
    return ::CompareFileTime(&ft1, &ft2) == 0;
}

bool operator!=(const FILETIME& ft1, const FILETIME& ft2)
{
    return !(ft1 == ft2);
}

bool operator<(const FILETIME& ft1, const FILETIME& ft2)
{
    return ::CompareFileTime(&ft1, &ft2) < 0;
}

bool operator>=(const FILETIME& ft1, const FILETIME& ft2)
{
    return !(ft1 < ft2);
}

bool operator>(const FILETIME& ft1, const FILETIME& ft2)
{
    return ft2 < ft1;
}

bool operator<=(const FILETIME& ft1, const FILETIME& ft2)
{
    return !(ft1 > ft2);
}

} // namespace fusion
