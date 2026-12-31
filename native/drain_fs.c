// Operaciones de disco que Blood no ofrece: abrir sin seguir enlaces, listar con identidad y
// mover por handle. Solo ejecuta y devuelve el código de error de Windows: las reglas están en Blood.
#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <winternl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

NTSYSAPI NTSTATUS NTAPI NtSetInformationFile(HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG, ULONG);
#ifndef FILE_OPEN_REPARSE_POINT
#define FILE_OPEN_REPARSE_POINT 0x00200000
#endif
#define RENAME_INFORMATION 10u
#define MAX_PATH_UNITS 32768u

static int32_t last(void) {
    DWORD e = GetLastError();
    return e ? (int32_t)e : ERROR_GEN_FAILURE;
}

static wchar_t *units(const uint8_t *text, size_t len, size_t *out) {
    if (len > MAX_PATH_UNITS * 3u) return NULL;
    int n = len ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)text, (int)len, NULL, 0) : 0;
    if (len && !n) return NULL;
    wchar_t *w = malloc(((size_t)n + 1) * sizeof *w);
    if (!w) return NULL;
    if (n) MultiByteToWideChar(CP_UTF8, 0, (const char *)text, (int)len, w, n);
    w[n] = 0;
    // Un cero en el medio cortaría la ruta en otro lugar.
    if (wcslen(w) != (size_t)n) { free(w); return NULL; }
    if (out) *out = (size_t)n;
    return w;
}

// Con el prefijo \\?\ Windows toma el nombre literal, sin límite de largo ni barras comunes.
static wchar_t *verbatim(const uint8_t *text, size_t len) {
    size_t n = 0;
    wchar_t *w = units(text, len, &n);
    if (!w) return NULL;
    for (size_t i = 0; i < n; i++) if (w[i] == L'/') w[i] = L'\\';
    if (!wcsncmp(w, L"\\\\?\\", 4)) return w;
    bool unc = w[0] == L'\\' && w[1] == L'\\';
    const wchar_t *prefix = unc ? L"\\\\?\\UNC" : L"\\\\?\\";
    const wchar_t *rest = unc ? w + 1 : w;
    size_t total = wcslen(prefix) + wcslen(rest) + 1;
    wchar_t *out = malloc(total * sizeof *out);
    if (out) { wcscpy_s(out, total, prefix); wcscat_s(out, total, rest); }
    free(w);
    return out;
}

// Copia a UTF-8 sin el prefijo. Devuelve el largo, o 0 si no entra o no se puede representar.
static size_t plain(const wchar_t *w, size_t n, uint8_t *out, size_t cap) {
    size_t at = 0;
    if (n >= 8 && !wcsncmp(w, L"\\\\?\\UNC\\", 8)) {
        if (cap < 1) return 0;
        out[at++] = '\\';
        w += 7; n -= 7;
    } else if (n >= 4 && !wcsncmp(w, L"\\\\?\\", 4)) {
        w += 4; n -= 4;
    }
    int got = n ? WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, (int)n, (char *)out + at, (int)(cap - at), NULL, NULL) : 0;
    return got > 0 ? at + (size_t)got : 0;
}

// Los únicos accesos que Drain pide. No existe uno de lectura de contenido.
static bool access_of(uint32_t kind, DWORD *access) {
    static const DWORD table[] = {
        FILE_READ_ATTRIBUTES,                                   // 0 mirar
        FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES,             // 1 listar
        FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | DELETE,    // 2 mover una carpeta
        FILE_READ_ATTRIBUTES | DELETE,                          // 3 borrar un archivo de la cuarentena
        FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | FILE_ADD_SUBDIRECTORY | FILE_ADD_FILE | FILE_TRAVERSE, // 4 recibir
        FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | READ_CONTROL, // 5 comprobar el dueño
    };
    if (kind >= sizeof table / sizeof *table) return false;
    *access = table[kind] | SYNCHRONIZE;
    return true;
}

// Fijado: mientras siga abierto nadie puede mover ni borrar el objeto.
static DWORD share_of(uint32_t pinned) {
    return FILE_SHARE_READ | FILE_SHARE_WRITE | (pinned ? 0 : FILE_SHARE_DELETE);
}

// Si el último tramo es un enlace, abre el enlace mismo.
int32_t drain_fs_open(const uint8_t *path, size_t len, uint32_t kind, uint32_t pinned, uint64_t *out) {
    DWORD access;
    wchar_t *w = verbatim(path, len);
    if (!w || !access_of(kind, &access)) { free(w); return ERROR_INVALID_NAME; }
    HANDLE h = CreateFileW(w, access, share_of(pinned), NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    int32_t code = h == INVALID_HANDLE_VALUE ? last() : 0;
    free(w);
    *out = code ? 0 : (uint64_t)(uintptr_t)h;
    return code;
}

// Abre un hijo directo desde el handle del padre, sin volver a resolver la ruta.
int32_t drain_fs_open_child(uint64_t parent, const uint8_t *name, size_t len, uint32_t kind, uint32_t pinned, uint32_t dir, uint64_t *out) {
    DWORD access;
    size_t n = 0;
    *out = 0;
    wchar_t *w = units(name, len, &n);
    if (!w || !n || n > 255 || wcspbrk(w, L"\\/") || !access_of(kind, &access)) { free(w); return ERROR_INVALID_NAME; }
    UNICODE_STRING object = { .Length = (USHORT)(n * 2), .MaximumLength = (USHORT)(n * 2), .Buffer = w };
    OBJECT_ATTRIBUTES attributes;
    InitializeObjectAttributes(&attributes, &object, 0, (HANDLE)(uintptr_t)parent, NULL);
    IO_STATUS_BLOCK io;
    HANDLE h = NULL;
    ULONG options = FILE_OPEN_REPARSE_POINT | FILE_SYNCHRONOUS_IO_NONALERT | FILE_OPEN_FOR_BACKUP_INTENT | (dir ? FILE_DIRECTORY_FILE : 0);
    NTSTATUS status = NtCreateFile(&h, access, &attributes, &io, NULL, 0, share_of(pinned), FILE_OPEN, options, NULL, 0);
    free(w);
    if (status < 0) return (int32_t)RtlNtStatusToDosError(status);
    *out = (uint64_t)(uintptr_t)h;
    return 0;
}

void drain_fs_close(uint64_t h) {
    if (h) CloseHandle((HANDLE)(uintptr_t)h);
}

static int64_t join(DWORD high, DWORD low) { return (int64_t)(((uint64_t)high << 32) | low); }

// volumen, id, creado, modificado, tamaño, asignado, enlaces, atributos.
int32_t drain_fs_info(uint64_t handle, int64_t *out, size_t n) {
    if (n < 8) return ERROR_INVALID_PARAMETER;
    HANDLE h = (HANDLE)(uintptr_t)handle;
    BY_HANDLE_FILE_INFORMATION raw;
    FILE_STANDARD_INFO standard;
    if (!GetFileInformationByHandle(h, &raw)) return last();
    if (!GetFileInformationByHandleEx(h, FileStandardInfo, &standard, sizeof standard)) return last();
    out[0] = raw.dwVolumeSerialNumber;
    out[1] = join(raw.nFileIndexHigh, raw.nFileIndexLow);
    out[2] = join(raw.ftCreationTime.dwHighDateTime, raw.ftCreationTime.dwLowDateTime);
    out[3] = join(raw.ftLastWriteTime.dwHighDateTime, raw.ftLastWriteTime.dwLowDateTime);
    out[4] = join(raw.nFileSizeHigh, raw.nFileSizeLow);
    out[5] = standard.AllocationSize.QuadPart;
    out[6] = raw.nNumberOfLinks;
    out[7] = raw.dwFileAttributes;
    return 0;
}

// Ruta real del objeto abierto, con enlaces y alias resueltos.
int32_t drain_fs_final_path(uint64_t handle, uint8_t *out, size_t cap, uint64_t *used) {
    wchar_t *w = malloc(MAX_PATH_UNITS * sizeof *w);
    *used = 0;
    if (!w) return ERROR_OUTOFMEMORY;
    DWORD n = GetFinalPathNameByHandleW((HANDLE)(uintptr_t)handle, w, MAX_PATH_UNITS, FILE_NAME_NORMALIZED);
    int32_t code = !n ? last() : n >= MAX_PATH_UNITS ? ERROR_FILENAME_EXCED_RANGE : 0;
    if (!code && !(*used = plain(w, n, out, cap))) code = ERROR_NO_UNICODE_TRANSLATION;
    free(w);
    return code;
}

// Un lote de la carpeta en registros de 48 bytes más el nombre, alineados a 8:
// largo del registro u32, atributos u32, tamaño, asignado, modificado, id, largo del nombre u32, inválido u32.
// Devuelve ERROR_NO_MORE_FILES al terminar. `restart` vuelve a empezar la enumeración.
int32_t drain_fs_list(uint64_t handle, uint32_t restart, uint8_t *out, size_t cap, uint64_t *used) {
    __declspec(align(8)) uint8_t raw[32 * 1024];
    *used = 0;
    if (cap < sizeof raw * 2) return ERROR_INSUFFICIENT_BUFFER;
    FILE_INFO_BY_HANDLE_CLASS what = restart ? FileIdBothDirectoryRestartInfo : FileIdBothDirectoryInfo;
    if (!GetFileInformationByHandleEx((HANDLE)(uintptr_t)handle, what, raw, sizeof raw)) return last();
    size_t at = 0;
    for (size_t offset = 0;;) {
        const FILE_ID_BOTH_DIR_INFO *e = (const FILE_ID_BOTH_DIR_INFO *)(raw + offset);
        size_t n = e->FileNameLength / sizeof(wchar_t);
        bool dots = (n == 1 && e->FileName[0] == L'.') || (n == 2 && e->FileName[0] == L'.' && e->FileName[1] == L'.');
        if (!dots) {
            if (at + 48 + n * 3 + 8 > cap) return ERROR_INSUFFICIENT_BUFFER;
            uint32_t bad = 0;
            int got = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, e->FileName, (int)n, (char *)out + at + 48, (int)(n * 3), NULL, NULL);
            if (!got) {
                bad = 1;
                got = WideCharToMultiByte(CP_UTF8, 0, e->FileName, (int)n, (char *)out + at + 48, (int)(n * 3), NULL, NULL);
            }
            uint32_t size = (uint32_t)((48 + (size_t)got + 7) & ~(size_t)7);
            uint32_t head[2] = { size, e->FileAttributes }, tail[2] = { (uint32_t)got, bad };
            int64_t body[4] = { e->EndOfFile.QuadPart, e->AllocationSize.QuadPart, e->LastWriteTime.QuadPart, e->FileId.QuadPart };
            memcpy(out + at, head, 8);
            memcpy(out + at + 8, body, 32);
            memcpy(out + at + 40, tail, 8);
            at += size;
        }
        if (!e->NextEntryOffset) break;
        offset += e->NextEntryOffset;
    }
    *used = at;
    return 0;
}

// Mueve el objeto abierto adentro de `target` con ese nombre. Nunca reemplaza.
// Origen y destino son handles: un cambio de rutas en el medio no desvía el movimiento.
int32_t drain_fs_move_into(uint64_t source, uint64_t target, const uint8_t *name, size_t len) {
    typedef struct { BOOLEAN replace; HANDLE root; ULONG length; WCHAR name[1]; } Rename;
    size_t n = 0;
    wchar_t *w = units(name, len, &n);
    if (!w || !n || n > 255 || wcspbrk(w, L"\\/:")) { free(w); return ERROR_INVALID_NAME; }
    size_t total = offsetof(Rename, name) + n * 2;
    Rename *r = calloc(1, total + 8);
    if (!r) { free(w); return ERROR_OUTOFMEMORY; }
    r->root = (HANDLE)(uintptr_t)target;
    r->length = (ULONG)(n * 2);
    memcpy(r->name, w, n * 2);
    IO_STATUS_BLOCK io;
    NTSTATUS status = NtSetInformationFile((HANDLE)(uintptr_t)source, &io, r, (ULONG)total, RENAME_INFORMATION);
    free(r);
    free(w);
    return status < 0 ? (int32_t)RtlNtStatusToDosError(status) : 0;
}

// Borra el objeto abierto. Solo lo usa la purga de cuarentena.
int32_t drain_fs_delete(uint64_t handle) {
    FILE_DISPOSITION_INFO_EX info = { .Flags = FILE_DISPOSITION_FLAG_DELETE | FILE_DISPOSITION_FLAG_POSIX_SEMANTICS | FILE_DISPOSITION_FLAG_IGNORE_READONLY_ATTRIBUTE };
    return SetFileInformationByHandle((HANDLE)(uintptr_t)handle, FileDispositionInfoEx, &info, sizeof info) ? 0 : last();
}

// Toma el bloqueo de un archivo sin esperar. ERROR_LOCK_VIOLATION si otro proceso lo tiene.
int32_t drain_fs_lock(const uint8_t *path, size_t len, uint64_t *out) {
    *out = 0;
    wchar_t *w = verbatim(path, len);
    if (!w) return ERROR_INVALID_NAME;
    HANDLE h = CreateFileW(w, FILE_GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    int32_t code = h == INVALID_HANDLE_VALUE ? last() : 0;
    free(w);
    if (code) return code;
    OVERLAPPED o = {0};
    if (!LockFileEx(h, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, MAXDWORD, MAXDWORD, &o)) {
        code = last();
        CloseHandle(h);
        return code;
    }
    *out = (uint64_t)(uintptr_t)h;
    return 0;
}

// Raíz del volumen, número de serie y si es NTFS local.
int32_t drain_fs_volume(const uint8_t *path, size_t len, uint8_t *out, size_t cap, uint64_t *used, uint32_t *serial, uint32_t *local_ntfs) {
    wchar_t root[512], name[64];
    *used = 0; *serial = 0; *local_ntfs = 0;
    wchar_t *w = verbatim(path, len);
    if (!w) return ERROR_INVALID_NAME;
    BOOL ok = GetVolumePathNameW(w, root, 512);
    int32_t code = ok ? 0 : last();
    free(w);
    if (code) return code;
    DWORD number = 0;
    if (!GetVolumeInformationW(root, NULL, 0, &number, NULL, NULL, name, 64)) return last();
    *serial = number;
    *local_ntfs = GetDriveTypeW(root) != DRIVE_REMOTE && !wcscmp(name, L"NTFS");
    *used = plain(root, wcslen(root), out, cap);
    return *used ? 0 : ERROR_NO_UNICODE_TRANSLATION;
}

int32_t drain_fs_space(const uint8_t *path, size_t len, uint64_t *available) {
    ULARGE_INTEGER bytes = {0};
    wchar_t *w = verbatim(path, len);
    if (!w) return ERROR_INVALID_NAME;
    int32_t code = GetDiskFreeSpaceExW(w, &bytes, NULL, NULL) ? 0 : last();
    free(w);
    *available = bytes.QuadPart;
    return code;
}

static wchar_t *current_user(void) {
    HANDLE token;
    uint64_t buf[64];
    DWORD len = 0;
    wchar_t *text = NULL;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return NULL;
    if (GetTokenInformation(token, TokenUser, buf, sizeof buf, &len)) ConvertSidToStringSidW(((TOKEN_USER *)buf)->User.Sid, &text);
    CloseHandle(token);
    return text;
}

// 1 si la carpeta es de este usuario, o de Administradores si se creó con permisos elevados.
int32_t drain_fs_owned(uint64_t handle) {
    PSID owner = NULL;
    PSECURITY_DESCRIPTOR sd = NULL;
    wchar_t *sid = NULL, *me = current_user();
    int32_t yes = 0;
    if (me && GetSecurityInfo((HANDLE)(uintptr_t)handle, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, NULL, NULL, NULL, &sd) == ERROR_SUCCESS
        && ConvertSidToStringSidW(owner, &sid)) yes = !wcscmp(sid, me) || !wcscmp(sid, L"S-1-5-32-544");
    if (sid) LocalFree(sid);
    if (me) LocalFree(me);
    if (sd) LocalFree(sd);
    return yes;
}

// `exclusive`: solo entran este usuario y el sistema. Si no, hereda los permisos de la carpeta que la contiene.
int32_t drain_fs_mkdir(const uint8_t *path, size_t len, uint32_t exclusive) {
    wchar_t *w = verbatim(path, len), *me = NULL, sddl[512];
    if (!w) return ERROR_INVALID_NAME;
    int32_t code = 0;
    if (!exclusive) {
        code = CreateDirectoryW(w, NULL) ? 0 : last();
    } else if (!(me = current_user())) {
        code = last();
    } else {
        PSECURITY_DESCRIPTOR sd = NULL;
        _snwprintf_s(sddl, 512, _TRUNCATE, L"D:P(A;OICI;FA;;;%ls)(A;OICI;FA;;;SY)", me);
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, SDDL_REVISION_1, &sd, NULL)) code = last();
        SECURITY_ATTRIBUTES sa = { .nLength = sizeof sa, .lpSecurityDescriptor = sd };
        if (!code) code = CreateDirectoryW(w, &sa) ? 0 : last();
        if (sd) LocalFree(sd);
    }
    if (me) LocalFree(me);
    free(w);
    return code;
}

// Quita una carpeta solo si está vacía.
int32_t drain_fs_rmdir(const uint8_t *path, size_t len) {
    wchar_t *w = verbatim(path, len);
    if (!w) return ERROR_INVALID_NAME;
    int32_t code = RemoveDirectoryW(w) ? 0 : last();
    free(w);
    return code;
}

// Escribe un archivo propio completo y espera a que llegue al disco antes de volver.
int32_t drain_fs_save(const uint8_t *path, size_t len, const uint8_t *data, size_t size) {
    wchar_t *w = verbatim(path, len);
    if (!w || size > MAXDWORD) { free(w); return ERROR_INVALID_NAME; }
    size_t n = wcslen(w);
    wchar_t *tmp = malloc((n + 5) * sizeof *tmp);
    if (!tmp) { free(w); return ERROR_OUTOFMEMORY; }
    wcscpy_s(tmp, n + 5, w);
    wcscat_s(tmp, n + 5, L".tmp");
    int32_t code = 0;
    DWORD wrote = 0;
    HANDLE h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) code = last();
    else {
        if (!WriteFile(h, data, (DWORD)size, &wrote, NULL) || wrote != size || !FlushFileBuffers(h)) code = last();
        CloseHandle(h);
        if (!code && !MoveFileExW(tmp, w, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) code = last();
        if (code) DeleteFileW(tmp);
    }
    free(tmp);
    free(w);
    return code;
}
