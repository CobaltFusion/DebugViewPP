## An {fmt} v7 or earlier wrapper around OutputDebugString

This makes sending formatted message much more plesant and works on almost _any_ compiler, even with just C++11.

see: https://godbolt.org/z/ab68shhfP

Notice the example uses gcc4 to demonstrate because the mscv {fmt} is fixed at some higher version on compiler-explorer.
However the code below was checked working on vs2022 and gcc 4 (which is from 2014)
 
```
#define FMT_HEADER_ONLY
#include <fmt/format.h>

#include "windows.h"

template <typename... Args>
void DebugMessage(fmt::string_view format, Args &&... args)
{
    auto formatted = fmt::vformat(format, fmt::make_args_checked<Args...>(format, std::forward<Args>(args)...));
    OutputDebugStringA(formatted.data());
}

int main()
{
    const int answer = 42;
    DebugMessage("Just a message preceeded by the current thread-id\n");
    DebugMessage("The variable '{}' contains the value '{}'.\n", "answer", answer);
    return 0;
}
```

https://godbolt.org/z/49r7Ydq17

## An {fmt} v8 or later wrapper around OutputDebugString

see: https://godbolt.org/z/58TxqhKWP

Notice that the checks of format arguments are done at compile time by `fmt::make_format_args` and because of that, you need
a compiler with constexpr support.

```
#define FMT_HEADER_ONLY
#include <fmt/format.h>

#include "windows.h"

template <typename... Args>
void DebugMessage(fmt::string_view format, Args &&... args)
{
    auto formatted = fmt::vformat(format, fmt::make_format_args(std::forward<Args>(args)...));
    OutputDebugStringA(fmt::format("[tid {}] {}\n", ::GetCurrentThreadId(), formatted).data());
}

int main()
{
    const int answer = 42;
    DebugMessage("Just a message preceeded by the current thread-id");
    DebugMessage("The variable '{}' contains the value '{}'.", "answer", answer);
    return 0;
}
```

## An standard C++20 wrapper around OutputDebugString

If you are on C++20, fmt is included in the standard library and you can do this.
This has the advantage of having no extra library dependencies and format arguments checked at compile time.

https://godbolt.org/z/hrGW3Kn5P

```
#include <format>
#include <string_view>

#include "windows.h"

template <typename... Args>
void DebugMessage(std::string_view format_string, Args &&... args)
{
    auto formatted = std::vformat(format_string, std::make_format_args(std::forward<Args>(args)...));
    OutputDebugStringA(std::format("[tid {}] {}\n", ::GetCurrentThreadId(), formatted).data());
}

int main()
{
    const int answer = 42;
    DebugMessage("Just a message preceeded by the current thread-id\n");
    DebugMessage("The variable '{}' contains the value '{}'.\n", "answer", answer);
    return 0;
}
```

## A simple ostream wrapper

see: https://godbolt.org/z/b186hx5xM

If you are on an OLD compiler from before 2010, you can still do this,
this is old-school streaming, its slower and has no compile time checks.

```
#include <sstream>
#include <ostream>
#include <windows.h>
 
class dbgview_buffer : public std::stringbuf
{
public:
    ~dbgview_buffer() override {  sync(); }
 
    int sync()
    {
        OutputDebugString(str().c_str());
        str("");
        return 0;
    }
};

class dbgview_t : public std::ostream
{
public:
    dbgview_t() : std::ostream(&m_buf) {}
private:
    dbgview_buffer m_buf;
};
 
__declspec(selectany) dbgview_t dbgview;

int main()
{
    dbgview << "Just a message printing number " << 42;
    return 0;
}
```

## A plain C wrapper around OutputDebugString

All of the examples above are C++, but the same thing is easy in plain C with `vsnprintf`
(C99, or MSVC 2015 and later).

```
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>

void DebugMessage(const char *format, ...)
{
    char text[1024];
    char line[1200];
    va_list args;

    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);

    snprintf(line, sizeof line, "[tid %lu] %s\n", (unsigned long)GetCurrentThreadId(), text);
    OutputDebugStringA(line);
}

#ifndef NDEBUG
#define DBG(...) DebugMessage(__VA_ARGS__)
#else
#define DBG(...) ((void)0)
#endif

int main(void)
{
    const int answer = 42;

    DBG("Just a message preceded by the current thread-id");
    DBG("The variable '%s' contains the value '%d'.", "answer", answer);
    return 0;
}
```

Notes:

- `vsnprintf` and `snprintf` truncate a message that does not fit instead of overflowing the
  buffer, and always terminate the string. `line` is slightly larger than `text` to leave room
  for the thread id and the newline; check the return value of `vsnprintf` if a truncated
  message must be detected.
- `OutputDebugStringA` writes bytes: DebugView++ decodes valid UTF-8 and falls back to the ANSI
  code page otherwise, so build non-ASCII messages as UTF-8 (in Visual Studio: `/utf-8`).
- `OutputDebugString` still goes through the kernel when nothing is listening, so keep it out of
  hot loops; the `DBG` macro above removes the calls from release builds.

## A wide string wrapper around OutputDebugString

For code that already works with `wchar_t` (UTF-16), the same wrapper with the `W` function.
Unlike `snprintf`, `vswprintf` cannot truncate: it returns a negative value when the formatted
message does not fit, so the call is skipped in that case.

```
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <wchar.h>

void DebugMessageW(const wchar_t *format, ...)
{
    wchar_t text[1024];
    wchar_t line[1200];
    va_list args;
    int length;

    va_start(args, format);
    length = vswprintf(text, sizeof text / sizeof text[0], format, args);
    va_end(args);

    if (length < 0) /* the message did not fit in text */
        return;

    swprintf(line, sizeof line / sizeof line[0], L"[tid %lu] %ls\n", (unsigned long)GetCurrentThreadId(), text);
    OutputDebugStringW(line);
}
```

Both versions print the thread id as a prefix, the same as the `{fmt}` and `std::format`
examples above. Note that the wide message is inserted with `%ls` and not `%s`: `%ls` is the
wide string conversion for both MSVC and C99, while `%s` means a narrow `char *` in C99.
