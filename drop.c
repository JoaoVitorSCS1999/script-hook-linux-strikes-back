#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>

typedef struct { DWORD offset; BYTE value; } Edit;
typedef struct {
    const wchar_t *name;
    DWORD size;
    const char *original, *patched;
    const Edit *edits;
    DWORD count;
} Patch;
static const Patch patches[] = {
#include "changes.inc"
};

static BOOL matches(BCRYPT_ALG_HANDLE sha, BYTE *data, DWORD size, const char *expected) {
    BYTE digest[32];
    return BCryptHash(sha, NULL, 0, data, size, digest, sizeof digest) == 0 &&
           !memcmp(digest, expected, sizeof digest);
}

static BOOL read_exact(const wchar_t *path, BYTE *data, DWORD size) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    DWORD got;
    LARGE_INTEGER length;
    BOOL ok = GetFileSizeEx(file, &length) && length.QuadPart == size &&
              ReadFile(file, data, size, &got, NULL) && got == size;
    CloseHandle(file);
    return ok;
}

static BOOL apply(const wchar_t *root, const Patch *p, BCRYPT_ALG_HANDLE sha, BOOL optional) {
    wchar_t path[MAX_PATH], backup[MAX_PATH], temp[MAX_PATH];
    swprintf(path, MAX_PATH, L"%ls%ls", root, p->name);
    if (optional && GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES &&
        (GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND))
        return TRUE;
    BYTE *data = malloc(p->size);
    BOOL ok = FALSE;
    if (!data || !read_exact(path, data, p->size)) goto done;
    if (matches(sha, data, p->size, p->patched)) {
        ok = TRUE;
        goto done;
    }
    if (!matches(sha, data, p->size, p->original)) goto done;
    swprintf(backup, MAX_PATH, L"%ls.lsb-original", path);
    if (!CopyFileW(path, backup, TRUE) && GetLastError() != ERROR_FILE_EXISTS) goto done;
    if (!read_exact(backup, data, p->size) || !matches(sha, data, p->size, p->original)) goto done;
    for (DWORD i = 0; i < p->count; i++) data[p->edits[i].offset] = p->edits[i].value;
    if (!matches(sha, data, p->size, p->patched)) goto done;
    swprintf(temp, MAX_PATH, L"%ls.lsb-new", path);
    HANDLE out = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
    if (out == INVALID_HANDLE_VALUE) goto done;
    DWORD written;
    ok = WriteFile(out, data, p->size, &written, NULL) && written == p->size && FlushFileBuffers(out);
    CloseHandle(out);
    ok = ok && MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok) DeleteFileW(temp);
done:
    free(data);
    return ok;
}

typedef HRESULT (WINAPI *CreateInput)(HINSTANCE,DWORD,REFIID,LPVOID *,LPUNKNOWN);
static CreateInput create_input;
__declspec(dllexport) HRESULT WINAPI DirectInput8Create(HINSTANCE app, DWORD version, REFIID id,
                                                       LPVOID *out, LPUNKNOWN outer) {
    return create_input ? create_input(app, version, id, out, outer) : E_FAIL;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    wchar_t root[MAX_PATH], path[MAX_PATH];
    DWORD n = GetSystemDirectoryW(path, MAX_PATH);
    if (!n || n >= MAX_PATH - 16) return FALSE;
    wcscat(path, L"\\dinput8.dll");
    HMODULE real = LoadLibraryW(path);
    if (!real || real == self) return FALSE;
    create_input = (CreateInput)GetProcAddress(real, "DirectInput8Create");
    if (!create_input) return FALSE;
    n = GetModuleFileNameW(self, root, MAX_PATH);
    if (!n || n >= MAX_PATH - 64 || !wcsrchr(root, L'\\')) return TRUE;
    wcsrchr(root, L'\\')[1] = 0;
    swprintf(path, MAX_PATH, L"%lsLinux-Strikes-Back.log", root);
    FILE *log = _wfopen(path, L"w");
    BCRYPT_ALG_HANDLE sha;
    if (BCryptOpenAlgorithmProvider(&sha, BCRYPT_SHA256_ALGORITHM, NULL, 0) == 0) {
        BOOL ready = TRUE;
        for (size_t i = 0; i < ARRAYSIZE(patches); i++) {
            if (!apply(root, &patches[i], sha, i != 0)) {
                if (log) fprintf(log, "Unsupported or inaccessible file or backup: %ls\n", patches[i].name);
                ready = FALSE;
                break;
            }
        }
        BCryptCloseAlgorithmProvider(sha, 0);
        if (ready) {
            swprintf(path, MAX_PATH, L"%ls%ls", root, patches[0].name);
            HMODULE hook = LoadLibraryW(path);
            if (log) fputs(hook ? "Script Hook loaded\n" : "Script Hook failed to load\n", log);
        }
    } else if (log) fputs("SHA-256 unavailable\n", log);
    if (log) fclose(log);
    return TRUE;
}
