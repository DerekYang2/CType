#include "PlatformWindow.h"
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__linux__)
#include <X11/Xlib.h>
#include <cstdlib>
#include <unistd.h>
#include <vector>

static Display* cached_x11_display = nullptr;

static void close_cached_x11_display()
{
    if (cached_x11_display != nullptr)
    {
        XCloseDisplay(cached_x11_display);
        cached_x11_display = nullptr;
    }
}

static Display* get_x11_display()
{
    if (cached_x11_display == nullptr)
    {
        cached_x11_display = XOpenDisplay(nullptr);
        if (cached_x11_display != nullptr)
            std::atexit(close_cached_x11_display);
    }
    return cached_x11_display;
}
#endif

bool get_desktop_cursor_pos(int& x, int& y)
{
#ifdef _WIN32
    POINT pt;
    if (GetCursorPos(&pt))
    {
        x = (int)pt.x;
        y = (int)pt.y;
        return true;
    }
#elif defined(__linux__)
    Display* dpy = get_x11_display();
    if (dpy != nullptr)
    {
        Window root_ret = 0, child_ret = 0;
        int root_x = 0, root_y = 0, win_x = 0, win_y = 0;
        unsigned int mask_ret = 0;
        if (XQueryPointer(dpy, DefaultRootWindow(dpy), &root_ret, &child_ret, &root_x, &root_y, &win_x, &win_y, &mask_ret))
        {
            x = root_x;
            y = root_y;
            return true;
        }
    }
#endif
    return false;
}

bool set_window_bounds_atomic(void* native_handle, int x, int y, int w, int h)
{
#ifdef _WIN32
    if (native_handle != nullptr)
    {
        return SetWindowPos((HWND)native_handle, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE) != 0;
    }
#endif
    (void)native_handle; (void)x; (void)y; (void)w; (void)h;
    return false;
}

bool platform_atomic_replace_file(const wchar_t* tmp_path, const wchar_t* target_path)
{
#ifdef _WIN32
    if (tmp_path != nullptr && target_path != nullptr)
    {
        return MoveFileExW(tmp_path, target_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    }
#endif
    (void)tmp_path; (void)target_path;
    return false;
}

bool platform_chdir_to_executable_dir()
{
#ifdef _WIN32
    std::wstring buf(512, L'\0');
    for (;;)
    {
        DWORD len = GetModuleFileNameW(NULL, buf.data(), (DWORD)buf.size());
        if (len == 0)
            return false;
        if (len < buf.size() - 1)
        {
            buf.resize(len);
            break;
        }
        if (buf.size() >= 32768)
            return false;
        buf.resize(buf.size() * 2);
    }
    size_t slash = buf.find_last_of(L"\\/");
    if (slash == std::wstring::npos)
        return false;
    std::wstring dir = buf.substr(0, slash);
    if (dir.size() == 2 && dir[1] == L':')
        dir.push_back(L'\\');
    return SetCurrentDirectoryW(dir.c_str()) != 0;
#elif defined(__linux__)
    std::vector<char> buf(512);
    for (;;)
    {
        ssize_t len = readlink("/proc/self/exe", buf.data(), buf.size() - 1);
        if (len <= 0)
            return false;
        if ((size_t)len < buf.size() - 1)
        {
            buf[(size_t)len] = '\0';
            break;
        }
        if (buf.size() >= 32768)
            return false;
        buf.resize(buf.size() * 2);
    }
    std::string exe_path(buf.data());
    size_t slash = exe_path.find_last_of('/');
    if (slash == std::string::npos)
        return false;
    std::string dir = (slash == 0) ? "/" : exe_path.substr(0, slash);
    return chdir(dir.c_str()) == 0;
#else
    return false;
#endif
}
