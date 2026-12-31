// Tray, single instance and position of the panel. Only Windows calls: it decides nothing.
#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dwmapi.h>
#include <psapi.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WM_TRAY (WM_APP + 1)
#define WM_POKE (WM_APP + 2)
#define TRAY_ID 1u

enum {
    EV_LEFT = 1, EV_RIGHT = 2, EV_SHOW = 4, EV_WAKE = 8,
    EV_THEME = 16, EV_NOTICE = 32, EV_END = 64, EV_SCREEN = 128,
};

static HWND g_hwnd;
static HICON g_icon;
static HANDLE g_mutex;
static UINT g_taskbar, g_show;
static uint32_t g_events;
static bool g_added;
static wchar_t g_tip[128];
static LARGE_INTEGER g_click;

static wchar_t *wide(const uint8_t *text, size_t len) {
    if (len > 32768) return NULL;
    int n = len ? MultiByteToWideChar(CP_UTF8, 0, (const char *)text, (int)len, NULL, 0) : 0;
    wchar_t *w = calloc((size_t)n + 1, sizeof *w);
    if (w && n) MultiByteToWideChar(CP_UTF8, 0, (const char *)text, (int)len, w, n);
    return w;
}

static void copy_wide(wchar_t *dst, size_t cap, const uint8_t *text, size_t len) {
    wchar_t *w = wide(text, len);
    dst[0] = 0;
    if (w) wcsncpy_s(dst, cap, w, _TRUNCATE);
    free(w);
}

static NOTIFYICONDATAW tray_data(void) {
    NOTIFYICONDATAW d = { .cbSize = sizeof d, .hWnd = g_hwnd, .uID = TRAY_ID };
    d.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    d.uCallbackMessage = WM_TRAY;
    d.hIcon = g_icon;
    memcpy(d.szTip, g_tip, sizeof g_tip);
    return d;
}

static void tray_sync(void) {
    if (!g_hwnd || !g_icon) return;
    NOTIFYICONDATAW d = tray_data();
    if (g_added && Shell_NotifyIconW(NIM_MODIFY, &d)) return;
    g_added = Shell_NotifyIconW(NIM_ADD, &d);
    if (!g_added) return;
    d.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &d);
}

static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    // Explorer restarted: the icon has to be added again.
    if (msg == g_taskbar && msg) { g_added = false; tray_sync(); return 0; }
    if (msg == g_show && msg) { QueryPerformanceCounter(&g_click); g_events |= EV_SHOW; return 0; }
    switch (msg) {
    case WM_TRAY:
        switch (LOWORD(lp)) {
        case NIN_SELECT: case NIN_KEYSELECT:
            QueryPerformanceCounter(&g_click);
            g_events |= EV_LEFT;
            break;
        case WM_CONTEXTMENU: g_events |= EV_RIGHT; break;
        case NIN_BALLOONUSERCLICK: g_events |= EV_NOTICE; break;
        }
        return 0;
    case WM_POKE: g_events |= EV_WAKE; return 0;
    case WM_SETTINGCHANGE: g_events |= EV_THEME | EV_SCREEN; return 0;
    case WM_DISPLAYCHANGE: case WM_DPICHANGED: g_events |= EV_SCREEN | EV_THEME; return 0;
    case WM_CLOSE: g_events |= EV_END; return 0;
    case WM_ENDSESSION: if (wp) g_events |= EV_END; return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// 0 = open, 1 = there was one already and it was told, -1 = error. `key` tells data folders apart.
int32_t drain_shell_open(const uint8_t *key, size_t key_len) {
    wchar_t *k = wide(key, key_len);
    if (!k) return -1;
    wchar_t name[128];
    _snwprintf_s(name, 128, _TRUNCATE, L"DrainTray-%ls", k);
    free(k);
    wchar_t lock[160];
    _snwprintf_s(lock, 160, _TRUNCATE, L"Local\\%ls", name);
    g_show = RegisterWindowMessageW(L"DrainShowPanel");
    g_taskbar = RegisterWindowMessageW(L"TaskbarCreated");
    g_mutex = CreateMutexW(NULL, FALSE, lock);
    if (!g_mutex) return -1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        // The first one may still be starting.
        HWND other = NULL;
        for (int i = 0; i < 60 && !(other = FindWindowW(name, NULL)); i++) Sleep(50);
        if (other) {
            DWORD pid = 0;
            GetWindowThreadProcessId(other, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(other, g_show, 0, 0);
        }
        CloseHandle(g_mutex);
        g_mutex = NULL;
        return 1;
    }
    // The panel is small: WARP, the software renderer of Windows, draws it. That way the graphics
    // driver is not loaded, which on some Radeons leaves a thread spinning and 120 MB in use after
    // the window closes. BLOOD_UI_PREFER_WARP=0 uses the graphics card.
    if (!GetEnvironmentVariableW(L"BLOOD_UI_PREFER_WARP", NULL, 0)) SetEnvironmentVariableW(L"BLOOD_UI_PREFER_WARP", L"1");
    WNDCLASSW wc = { .lpfnWndProc = proc, .hInstance = GetModuleHandleW(NULL), .lpszClassName = name };
    if (!RegisterClassW(&wc)) return -1;
    // Hidden top-level window: message-only windows do not receive TaskbarCreated.
    g_hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, name, L"DrainTray", WS_POPUP, 0, 0, 0, 0, NULL, NULL, wc.hInstance, NULL);
    return g_hwnd ? 0 : -1;
}

void drain_shell_close(void) {
    if (g_added) {
        NOTIFYICONDATAW d = { .cbSize = sizeof d, .hWnd = g_hwnd, .uID = TRAY_ID };
        Shell_NotifyIconW(NIM_DELETE, &d);
        g_added = false;
    }
    if (g_hwnd) DestroyWindow(g_hwnd);
    if (g_icon) DestroyIcon(g_icon);
    if (g_mutex) CloseHandle(g_mutex);
    g_hwnd = NULL; g_icon = NULL; g_mutex = NULL;
}

uint32_t drain_shell_events(void) {
    uint32_t e = g_events;
    g_events = 0;
    return e;
}

// The worker thread calls it when it leaves something to show.
void drain_shell_wake(void) {
    if (g_hwnd) PostMessageW(g_hwnd, WM_POKE, 0, 0);
}

// Waits with no window open. Sleeps until a message arrives or the time runs out.
void drain_shell_wait(uint32_t ms) {
    if (!g_events) MsgWaitForMultipleObjectsEx(0, NULL, ms ? ms : INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    MSG m;
    while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
}

int32_t drain_shell_icon_size(void) {
    UINT dpi = GetDpiForSystem();
    HWND bar = FindWindowW(L"Shell_TrayWnd", NULL);
    if (bar) dpi = GetDpiForWindow(bar);
    return GetSystemMetricsForDpi(SM_CXSMICON, dpi ? dpi : 96);
}

// Straight-alpha `rgba`, `size` by `size`.
int32_t drain_shell_icon(const uint8_t *rgba, size_t len, int32_t size, const uint8_t *tip, size_t tip_len) {
    if (size < 8 || size > 256 || len != (size_t)size * (size_t)size * 4) return 0;
    BITMAPV5HEADER h = { .bV5Size = sizeof h, .bV5Width = size, .bV5Height = -size, .bV5Planes = 1, .bV5BitCount = 32, .bV5Compression = BI_BITFIELDS };
    h.bV5RedMask = 0x00ff0000; h.bV5GreenMask = 0x0000ff00; h.bV5BlueMask = 0x000000ff; h.bV5AlphaMask = 0xff000000;
    uint32_t *px = NULL;
    HDC dc = GetDC(NULL);
    HBITMAP color = CreateDIBSection(dc, (BITMAPINFO *)&h, DIB_RGB_COLORS, (void **)&px, NULL, 0);
    ReleaseDC(NULL, dc);
    HBITMAP mask = CreateBitmap(size, size, 1, 1, NULL);
    HICON icon = NULL;
    if (color && mask && px) {
        for (size_t i = 0; i < (size_t)size * (size_t)size; i++) {
            const uint8_t *p = rgba + i * 4;
            px[i] = ((uint32_t)p[3] << 24) | ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
        }
        ICONINFO info = { .fIcon = TRUE, .hbmMask = mask, .hbmColor = color };
        icon = CreateIconIndirect(&info);
    }
    if (color) DeleteObject(color);
    if (mask) DeleteObject(mask);
    if (!icon) return 0;
    HICON old = g_icon;
    g_icon = icon;
    copy_wide(g_tip, 128, tip, tip_len);
    tray_sync();
    if (old) DestroyIcon(old);
    return g_added ? 1 : 0;
}

// Windows notification from the tray icon.
void drain_shell_notice(const uint8_t *title, size_t title_len, const uint8_t *body, size_t body_len) {
    if (!g_added) return;
    NOTIFYICONDATAW d = tray_data();
    d.uFlags = NIF_INFO | NIF_REALTIME;
    d.dwInfoFlags = NIIF_USER | NIIF_RESPECT_QUIET_TIME;
    copy_wide(d.szInfoTitle, 64, title, title_len);
    copy_wide(d.szInfo, 256, body, body_len);
    Shell_NotifyIconW(NIM_MODIFY, &d);
}

static bool reg_dword(const wchar_t *path, const wchar_t *name, DWORD *out) {
    DWORD size = sizeof *out;
    return RegGetValueW(HKEY_CURRENT_USER, path, name, RRF_RT_REG_DWORD, NULL, out, &size) == ERROR_SUCCESS;
}

int32_t drain_shell_light(void) {
    DWORD v = 0;
    return reg_dword(L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"SystemUsesLightTheme", &v) && v ? 1 : 0;
}

int32_t drain_shell_reduced(void) {
    BOOL on = TRUE;
    return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0) && !on ? 1 : 0;
}

// `items` are "id\ttext" lines. An empty line is a separator. Returns the chosen id or 0.
int32_t drain_shell_menu(const uint8_t *items, size_t len) {
    wchar_t *text = wide(items, len);
    HMENU menu = CreatePopupMenu();
    if (!text || !menu) { free(text); if (menu) DestroyMenu(menu); return 0; }
    wchar_t *next = NULL;
    for (wchar_t *line = text; line; line = next) {
        next = wcschr(line, L'\n');
        if (next) *next++ = 0;
        wchar_t *tab = wcschr(line, L'\t');
        if (tab) { *tab = 0; AppendMenuW(menu, MF_STRING, (UINT_PTR)_wtoi(line), tab + 1); }
        else if (next) AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    }
    free(text);
    SetMenuDefaultItem(menu, 0, TRUE);
    POINT at;
    GetCursorPos(&at);
    // Without this the menu does not close when clicking outside.
    SetForegroundWindow(g_hwnd);
    int32_t id = (int32_t)TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, at.x, at.y, g_hwnd, NULL);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
    return id;
}

// Rectangle of the icon and work area of its monitor, in pixels: icon l,t,r,b, work l,t,r,b and DPI.
// Returns 0 if Windows does not report the icon, and then uses the main monitor.
int32_t drain_shell_place(int32_t *out, size_t n) {
    if (n < 10) return 0;
    RECT icon = {0};
    NOTIFYICONIDENTIFIER id = { .cbSize = sizeof id, .hWnd = g_hwnd, .uID = TRAY_ID };
    bool found = g_added && SUCCEEDED(Shell_NotifyIconGetRect(&id, &icon));
    POINT p = found ? (POINT){ (icon.left + icon.right) / 2, (icon.top + icon.bottom) / 2 } : (POINT){0, 0};
    HMONITOR mon = MonitorFromPoint(p, found ? MONITOR_DEFAULTTONEAREST : MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = { .cbSize = sizeof mi };
    if (!GetMonitorInfoW(mon, &mi)) SystemParametersInfoW(SPI_GETWORKAREA, 0, &mi.rcWork, 0);
    UINT dx = 96, dy = 96;
    GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy);
    int32_t v[10] = { icon.left, icon.top, icon.right, icon.bottom, mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.bottom, (int32_t)dx, 0 };
    memcpy(out, v, sizeof v);
    return found ? 1 : 0;
}

static BOOL CALLBACK find_panel(HWND hwnd, LPARAM lp) {
    wchar_t title[32];
    if (hwnd != g_hwnd && GetWindowTextW(hwnd, title, 32) && !wcscmp(title, L"Drain")) { *(HWND *)lp = hwnd; return FALSE; }
    return TRUE;
}

static HWND panel(void) {
    HWND found = NULL;
    EnumThreadWindows(GetCurrentThreadId(), find_panel, (LPARAM)&found);
    return found;
}

// Drain draws its own corners: the Windows ones are turned off. Returns 1 if it ended up in front.
int32_t drain_shell_dress(void) {
    HWND hwnd = panel();
    if (!hwnd) return 0;
    int corner = 1; // DWMWCP_DONOTROUND
    COLORREF none = 0xFFFFFFFE; // DWMWA_COLOR_NONE
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof corner);
    DwmSetWindowAttribute(hwnd, 34, &none, sizeof none);
    if (IsWindowVisible(hwnd) && GetForegroundWindow() != hwnd) SetForegroundWindow(hwnd);
    return GetForegroundWindow() == hwnd ? 1 : 0;
}

// WARP spreads each frame over every core and its threads spin while waiting. Two are enough for
// the panel and the scan, and scrolling a list uses a quarter of the CPU.
// `few` at 0 gives them all back, to create the window faster.
void drain_shell_cores(int32_t few) {
    ULONG size = 0, ids[2], n = 0;
    BYTE seen[2] = {0};
    if (!few) { SetProcessDefaultCpuSets(GetCurrentProcess(), NULL, 0); return; }
    GetSystemCpuSetInformation(NULL, 0, &size, GetCurrentProcess(), 0);
    uint8_t *all = size ? malloc(size) : NULL;
    if (all && GetSystemCpuSetInformation((SYSTEM_CPU_SET_INFORMATION *)all, size, &size, GetCurrentProcess(), 0)) {
        for (ULONG at = 0; at < size && n < 2;) {
            SYSTEM_CPU_SET_INFORMATION *c = (SYSTEM_CPU_SET_INFORMATION *)(all + at);
            // Two different cores, not two threads of the same one.
            if (c->Type == CpuSetInformation && (!n || c->CpuSet.CoreIndex != seen[0])) { seen[n] = c->CpuSet.CoreIndex; ids[n++] = c->CpuSet.Id; }
            at += c->Size;
        }
        if (n == 2) SetProcessDefaultCpuSets(GetCurrentProcess(), ids, n);
    }
    free(all);
}

// From the last request to open until now, in microseconds. -1 if there was none.
int64_t drain_shell_since_click(void) {
    LARGE_INTEGER now, f;
    if (!g_click.QuadPart) return -1;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&f);
    return (now.QuadPart - g_click.QuadPart) * 1000000 / f.QuadPart;
}

// Gives back to the system the pages that are not needed with the panel closed.
void drain_shell_trim(void) {
    HeapCompact(GetProcessHeap(), 0);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

// Start with Windows: a value of its own in the user's Run key. mode 0 = ask, 1 = set, 2 = remove.
int32_t drain_shell_autostart(int32_t mode) {
    static const wchar_t *path = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    wchar_t exe[1024], line[1040];
    DWORD n = GetModuleFileNameW(NULL, exe, 1024);
    if (!n || n >= 1024) return -1;
    _snwprintf_s(line, 1040, _TRUNCATE, L"\"%ls\" --tray", exe);
    if (mode == 1) {
        DWORD bytes = (DWORD)((wcslen(line) + 1) * sizeof(wchar_t));
        return RegSetKeyValueW(HKEY_CURRENT_USER, path, L"Drain", REG_SZ, line, bytes) == ERROR_SUCCESS ? 1 : -1;
    }
    if (mode == 2) {
        LSTATUS s = RegDeleteKeyValueW(HKEY_CURRENT_USER, path, L"Drain");
        return s == ERROR_SUCCESS || s == ERROR_FILE_NOT_FOUND ? 0 : -1;
    }
    wchar_t now[1040];
    DWORD size = sizeof now;
    if (RegGetValueW(HKEY_CURRENT_USER, path, L"Drain", RRF_RT_REG_SZ, NULL, now, &size) != ERROR_SUCCESS) return 0;
    return _wcsicmp(now, line) == 0 ? 1 : 0;
}

// Only for Linux: here the window hears everything and `ui.desktop` opens files and folders.
int32_t drain_shell_fd(void) { return -1; }
void drain_shell_offer(const uint8_t *items, size_t len) { (void)items; (void)len; }
int32_t drain_shell_browse(const uint8_t *target, size_t len, int32_t folder) { (void)target; (void)len; (void)folder; return 0; }
int32_t drain_shell_pick(const uint8_t *title, size_t title_len, const uint8_t *ok, size_t ok_len) { (void)title; (void)title_len; (void)ok; (void)ok_len; return 0; }
int32_t drain_shell_picked(uint8_t *out, size_t cap, uint64_t *used) { (void)out; (void)cap; *used = 0; return 0; }
