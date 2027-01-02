// What is running, for the programs development tools leave behind. It reads names, memory and
// times, and closes a program only if it is still the same one. What may be closed is decided in Blood.
#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2ipdef.h>
#include <windows.h>
#include <iphlpapi.h>
#include <winternl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define COMMAND_LINE 60
#define TOO_SMALL ((NTSTATUS)0xC0000004)
#define ALIGN8(n) (((n) + 7u) & ~(size_t)7)

// The documented structure hides these fields. Their order has not changed since Windows 7.
typedef struct {
    ULONG next, threads;
    LARGE_INTEGER private_bytes;
    ULONG faults, most_threads;
    ULONGLONG cycles;
    LARGE_INTEGER created, user, kernel;
    UNICODE_STRING name;
    LONG priority;
    HANDLE pid, parent;
    ULONG handles, session;
} Running;

typedef struct { uint32_t size, pid, parent, mine; int64_t created; uint64_t bytes; uint32_t name_len, pad; } Row;

static int64_t when(FILETIME t) { return (int64_t)(((uint64_t)t.dwHighDateTime << 32) | t.dwLowDateTime); }

static int32_t last(void) {
    DWORD e = GetLastError();
    return e ? (int32_t)e : ERROR_GEN_FAILURE;
}

static size_t utf8(const wchar_t *w, size_t n, uint8_t *out, size_t cap) {
    int got = n && cap ? WideCharToMultiByte(CP_UTF8, 0, w, (int)n, (char *)out, (int)cap, NULL, NULL) : 0;
    return got > 0 ? (size_t)got : 0;
}

// Every program, one `Row` after another with its name behind. `mine`: it belongs to this session.
int32_t drain_proc_list(uint8_t *out, size_t cap, uint64_t *used) {
    *used = 0;
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    ULONG size = 1u << 20;
    uint8_t *all = NULL;
    NTSTATUS s = TOO_SMALL;
    for (int i = 0; i < 6 && s == TOO_SMALL; i++) {
        free(all);
        if (!(all = malloc(size))) return ERROR_OUTOFMEMORY;
        ULONG need = 0;
        s = NtQuerySystemInformation(SystemProcessInformation, all, size, &need);
        size = (need > size ? need : size) + (1u << 18);
    }
    if (s < 0) { free(all); return ERROR_GEN_FAILURE; }
    size_t at = 0;
    for (uint8_t *p = all;;) {
        Running *r = (Running *)p;
        size_t room = cap > at + sizeof(Row) ? cap - at - sizeof(Row) : 0;
        size_t want = (size_t)r->name.Length / 2 * 3;
        if (room < ALIGN8(want)) { free(all); return ERROR_INSUFFICIENT_BUFFER; }
        size_t n = utf8(r->name.Buffer, r->name.Length / 2, out + at + sizeof(Row), want);
        Row row = {
            .size = (uint32_t)ALIGN8(sizeof(Row) + n), .pid = (uint32_t)(uintptr_t)r->pid, .parent = (uint32_t)(uintptr_t)r->parent,
            .mine = r->session == session, .created = r->created.QuadPart, .bytes = (uint64_t)r->private_bytes.QuadPart, .name_len = (uint32_t)n,
        };
        memcpy(out + at, &row, sizeof row);
        at += row.size;
        if (!r->next) break;
        p += r->next;
    }
    free(all);
    *used = at;
    return 0;
}

// Opens a program only if it is the one that started at `created` and it belongs to this user.
static HANDLE same(uint32_t pid, int64_t created, DWORD access, int32_t *code) {
    HANDLE h = pid ? OpenProcess(access | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : NULL, its = NULL, mine = NULL;
    if (!h) { *code = pid ? last() : ERROR_INVALID_PARAMETER; return NULL; }
    FILETIME c, e, k, u;
    uint8_t a[256], b[256];
    DWORD n = 0;
    if (!GetProcessTimes(h, &c, &e, &k, &u) || when(c) != created) *code = ERROR_FILE_NOT_FOUND;
    else if (!OpenProcessToken(h, TOKEN_QUERY, &its) || !OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &mine)
             || !GetTokenInformation(its, TokenUser, a, sizeof a, &n) || !GetTokenInformation(mine, TokenUser, b, sizeof b, &n)
             || !EqualSid(((TOKEN_USER *)a)->User.Sid, ((TOKEN_USER *)b)->User.Sid)) *code = ERROR_ACCESS_DENIED;
    else *code = 0;
    if (its) CloseHandle(its);
    if (mine) CloseHandle(mine);
    if (*code) { CloseHandle(h); return NULL; }
    return h;
}

// Path of the program, a line break and its command line. Only for programs of this user.
int32_t drain_proc_about(uint32_t pid, int64_t created, uint8_t *out, size_t cap, uint64_t *used) {
    *used = 0;
    int32_t code = 0;
    HANDLE h = same(pid, created, 0, &code);
    if (!h) return code;
    wchar_t *w = malloc(32768 * sizeof *w);
    DWORD n = 32767;
    size_t at = 0;
    if (w && QueryFullProcessImageNameW(h, 0, w, &n)) at = utf8(w, n, out, cap);
    if (at < cap) out[at++] = '\n';
    ULONG size = 65536 + 256, need = 0;
    uint8_t *line = malloc(size);
    if (line && NtQueryInformationProcess(h, (PROCESSINFOCLASS)COMMAND_LINE, line, size, &need) >= 0) {
        UNICODE_STRING *s = (UNICODE_STRING *)line;
        at += utf8(s->Buffer, s->Length / 2, out + at, cap - at);
    }
    free(line);
    free(w);
    CloseHandle(h);
    *used = at;
    return 0;
}

typedef struct { uint32_t *out; size_t cap, n; } Found;

static BOOL CALLBACK window(HWND h, LPARAM p) {
    Found *f = (Found *)p;
    HWND owner = GetWindow(h, GW_OWNER);
    // A terminal keeps an invisible window for each console and owns it.
    if (!IsWindowVisible(h) && !(owner && IsWindowVisible(owner))) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid && f->n < f->cap) f->out[f->n++] = pid;
    return TRUE;
}

// Programs with something to look at on the desktop.
uint64_t drain_proc_windows(uint32_t *out, size_t cap) {
    Found f = { out, cap, 0 };
    EnumWindows(window, (LPARAM)&f);
    return f.n;
}

static uint32_t port(DWORD raw) { return ((raw & 0xFF) << 8) | ((raw >> 8) & 0xFF); }

static size_t ports(ULONG family, uint32_t *out, size_t cap, size_t n) {
    DWORD size = 0;
    void *all = NULL;
    for (int i = 0; i < 4; i++) {
        DWORD code = GetExtendedTcpTable(all, &size, FALSE, family, TCP_TABLE_OWNER_PID_ALL, 0);
        if (!code) break;
        free(all);
        all = NULL;
        if (code != ERROR_INSUFFICIENT_BUFFER) return n;
        size += 4096;
        if (!(all = malloc(size))) return n;
    }
    if (!all) return n;
    DWORD rows = *(DWORD *)all;
    for (DWORD i = 0; i < rows; i++) {
        DWORD state, from, to, pid;
        if (family == AF_INET) {
            MIB_TCPROW_OWNER_PID *r = &((MIB_TCPTABLE_OWNER_PID *)all)->table[i];
            state = r->dwState; from = r->dwLocalPort; to = r->dwRemotePort; pid = r->dwOwningPid;
        } else {
            MIB_TCP6ROW_OWNER_PID *r = &((MIB_TCP6TABLE_OWNER_PID *)all)->table[i];
            state = r->dwState; from = r->dwLocalPort; to = r->dwRemotePort; pid = r->dwOwningPid;
        }
        if ((state != MIB_TCP_STATE_LISTEN && state != MIB_TCP_STATE_ESTAB) || n + 4 > cap) continue;
        bool open = state == MIB_TCP_STATE_LISTEN;
        out[n++] = pid;
        out[n++] = open;
        out[n++] = port(from);
        out[n++] = open ? 0 : port(to);
    }
    free(all);
    return n;
}

// Four numbers for each connection: program, 1 if it waits for others, its port and the one at the other end.
uint64_t drain_proc_ports(uint32_t *out, size_t cap) { return ports(AF_INET6, out, cap, ports(AF_INET, out, cap, 0)); }

// Free and total memory of the computer.
int32_t drain_proc_memory(uint64_t *available, uint64_t *total) {
    MEMORYSTATUSEX m = { .dwLength = sizeof m };
    if (!GlobalMemoryStatusEx(&m)) return last();
    *available = m.ullAvailPhys;
    *total = m.ullTotalPhys;
    return 0;
}

uint32_t drain_proc_me(void) { return GetCurrentProcessId(); }

// Closes a program if it is still the same one, and waits a moment for it to go.
int32_t drain_proc_stop(uint32_t pid, int64_t created) {
    if (pid == GetCurrentProcessId()) return ERROR_ACCESS_DENIED;
    int32_t code = 0;
    HANDLE h = same(pid, created, PROCESS_TERMINATE | SYNCHRONIZE, &code);
    if (!h) return code;
    code = TerminateProcess(h, 1) ? 0 : last();
    if (!code && WaitForSingleObject(h, 2000) != WAIT_OBJECT_0) code = WAIT_TIMEOUT;
    CloseHandle(h);
    return code;
}
