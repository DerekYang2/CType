#include "FileExplorer.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <string>
#elif defined(__linux__) || defined(__APPLE__) || defined(__MACH__)
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

void open_path(std::string path)
{
    if (path.empty()) return;
#ifdef _WIN32
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    if (wlen > 0)
    {
        std::wstring wpath((size_t)wlen, L'\0');
        if (MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wpath.data(), wlen) > 0)
        {
            ShellExecuteW(NULL, L"open", wpath.c_str(), NULL, NULL, SW_SHOWDEFAULT);
            return;
        }
    }
    ShellExecuteA(NULL, "open", path.c_str(), NULL, NULL, SW_SHOWDEFAULT);
#elif defined(__linux__) || defined(__APPLE__) || defined(__MACH__)
    pid_t pid = fork();
    if (pid == 0)
    {
        // Double-fork so the child is reparented to init and never leaves zombies
        pid_t grand = fork();
        if (grand == 0)
        {
            setsid();
#if defined(__APPLE__) || defined(__MACH__)
            execlp("open", "open", path.c_str(), (char*)nullptr);
#else
            execlp("xdg-open", "xdg-open", path.c_str(), (char*)nullptr);
#endif
            _exit(127);
        }
        _exit(0);
    } else if (pid > 0)
    {
        int status = 0;
        waitpid(pid, &status, 0);
    }
#endif
}
