// SPDX-License-Identifier: GPL-3.0-only
// Lost World Maker.exe: starts the program with the Python that is beside it
#define UNICODE
#include <windows.h>
#include <wchar.h>
int WINAPI wWinMain(HINSTANCE a, HINSTANCE b, PWSTR args, int show) {
    static WCHAR dir[32768], line[65536]; GetModuleFileNameW(0, dir, 32768); WCHAR *e = wcsrchr(dir, L'\\'); if (e) *e = 0;
    _snwprintf(line, 65535, L"\"%ls\\app\\python\\pythonw.exe\" \"%ls\\app\\maker.py\" %ls", dir, dir, args);
    STARTUPINFOW s = {sizeof s}; PROCESS_INFORMATION p;
    if (!CreateProcessW(0, line, 0, 0, FALSE, 0, 0, dir, &s, &p)) { MessageBoxW(0, L"The program is not whole. Unzip all of it into one folder, and start it from there.", L"Lost World Maker", MB_ICONERROR); return 1; }
    CloseHandle(p.hThread); CloseHandle(p.hProcess); return 0;
}
