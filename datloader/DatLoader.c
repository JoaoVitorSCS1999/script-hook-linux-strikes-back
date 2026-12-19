// DatLoader: carrega arquivos soltos no lugar de entradas dos DATs, sem QuickBMS e sem alterar os DATs.
// Pasta lida: <jogo>/DatLoader/**  (mesma árvore que o QuickBMS extrai: CHARS/SUPER_CHARACTER_TEXTURE/BODY/X.TEXTURE).
// Mecanismo (ver README.md):
//  1. o índice de cada DAT (.CC4TAD) fica na memória do jogo em big-endian: records[count] {u64 off, u32 stored, u32 size}
//     seguidos de hashes[count] (u64 FNV-1a de CAMINHO_MAIUSCULO com '\\', ordenados). Achamos o hash do arquivo solto
//     por varredura de memória, descobrimos o record e trocamos por {FAKE_BASE+k, len, len} (flags 0 = sem compressão).
//  1b. arquivo solto SEM entrada no jogo (caminho novo): desvio do resolvedor caminho->record do motor (exe+0x33f7ac0, ver
//      docs/research/datloader-new-entries.md). Se o motor não acha o caminho, devolvemos o record virtual e um DAT já carregado.
//  2. ReadFile/SetFilePointerEx são desviados: leituras com posição >= FAKE_BASE saem da memória (o arquivo solto).
// Log: DatLoader.log na pasta do jogo.
// Build: ver mods/dat-loader/README.md
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
#include <ctype.h>
#include "MinHook.h"

#define FAKE_BASE 0x4000000000ULL      // 256 GB: acima de qualquer DAT, abaixo do limite de 40 bits do campo de offset
#define FAKE_ALIGN 0x1000ULL
#define MAX_FILES 4096
#define MAX_VCUR 512
#define CHUNK (8u << 20)

typedef struct {
    char key[512];          // caminho em maiúsculas com '\\' (a chave do hash)
    uint64_t hash;
    uint8_t *data; uint32_t len;
    uint64_t vbase;
    int memswap;            // record trocado na RAM pela varredura
    int patched; int hits;  // quantos records foram trocados
    int aliased;            // chave reescrita (AUDIO\\X -> AUDIO\\PC\\X, o jogo guarda audio em audio/pc/...)
    int have_orig; uint64_t o_off; uint32_t o_stored, o_size; char o_arch[64];   // record original lido do .hdr em disco
} Loose;

static Loose g_files[MAX_FILES];
static uint64_t g_diag_off[64]; static uint32_t g_diag_st[64], g_diag_sz[64]; static int g_diag_n;
static volatile LONG g_bigreads, g_diaghits;
static int g_count;
static volatile LONG g_reads, g_vreads;

static void report(const char *fmt, ...) {
    FILE *f = fopen("DatLoader.log", "a");
    if (!f) return;
    va_list ap; va_start(ap, fmt);
    fprintf(f, "%llu ", (unsigned long long)GetTickCount64());
    vfprintf(f, fmt, ap); fputc('\n', f);
    va_end(ap); fclose(f);
}

static uint64_t fnv64(const char *s) {
    uint64_t k = 0xcbf29ce484222325ULL;
    for (; *s; s++) k = (k ^ (uint8_t)*s) * 1099511628211ULL;
    return k;
}
static uint64_t be64(const uint8_t *p) { uint64_t v = 0; for (int i = 0; i < 8; i++) v = v << 8 | p[i]; return v; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
__attribute__((unused)) static void put_be64(uint8_t *p, uint64_t v) { for (int i = 7; i >= 0; i--) { p[i] = (uint8_t)v; v >>= 8; } }
static void put_be32(uint8_t *p, uint32_t v) { for (int i = 3; i >= 0; i--) { p[i] = (uint8_t)v; v >>= 8; } }

// ---------- 1. arquivos soltos ----------
static void scan_dir(const char *root, const char *rel) {
    char pat[MAX_PATH * 2];
    snprintf(pat, sizeof pat, "%s\\%s*", root, rel);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        char sub[MAX_PATH * 2];
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            snprintf(sub, sizeof sub, "%s%s\\", rel, fd.cFileName);
            scan_dir(root, sub);
            continue;
        }
        if (g_count >= MAX_FILES) break;
        char full[MAX_PATH * 2];
        snprintf(full, sizeof full, "%s\\%s%s", root, rel, fd.cFileName);
        HANDLE f = CreateFileA(full, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (f == INVALID_HANDLE_VALUE) continue;
        DWORD sz = GetFileSize(f, NULL), got = 0;
        uint8_t *buf = sz ? malloc(sz) : NULL;
        if (!buf || !ReadFile(f, buf, sz, &got, NULL) || got != sz) { free(buf); CloseHandle(f); continue; }
        CloseHandle(f);
        Loose *L = &g_files[g_count++];
        snprintf(L->key, sizeof L->key, "%s%s", rel, fd.cFileName);
        for (char *c = L->key; *c; c++) { if (*c == '/') *c = '\\'; else *c = (char)toupper((unsigned char)*c); }
        L->hash = fnv64(L->key); L->data = buf; L->len = sz;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

// ---------- 2. record original (disco) e troca na memória ----------
// O jogo guarda os records dos DATs na RAM em little-endian, 16 bytes: {u64 off|flags, u32 stored, u32 size} (verificado
// no jogo 2026-12-18: BODY_LEIA_SLAVE_BACK_DIFF = 65febf16 0000000a 7d670000 fe560500). Lemos o mesmo record do .hdr
// em disco (big-endian) e procuramos esses 16 bytes exatos na memória.
static int lookup_in_dat(const char *path, Loose *L) {
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    uint8_t first[8]; DWORD got = 0; int found = 0; uint8_t *d = NULL;
    do {
        if (!ReadFile(f, first, 8, &got, NULL) || got != 8) break;
        int32_t off; uint32_t len; memcpy(&off, first, 4); memcpy(&len, first + 4, 4);
        LONGLONG pos = off < 0 ? -256LL * off : off;
        if (len < 64 || len > 0x4000000) break;
        d = malloc(len); LARGE_INTEGER li; li.QuadPart = pos;
        if (!d || !SetFilePointerEx(f, li, NULL, FILE_BEGIN) || !ReadFile(f, d, len, &got, NULL) || got != len) break;
        if (memcmp(d + 4, ".CC4", 4)) break;
        uint32_t count = be32(d + 20), nodes = be32(d + 24), names = be32(d + 28);
        uint64_t base = 44ULL + names + (uint64_t)nodes * 12, hashes = base + (uint64_t)count * 16;
        if (hashes + (uint64_t)count * 8 > len) break;
        uint32_t lo = 0, hi = count;                                 // hashes ordenados: busca binária
        while (lo < hi) { uint32_t m = (lo + hi) / 2; uint64_t v = be64(d + hashes + (uint64_t)m * 8);
            if (v < L->hash) lo = m + 1; else hi = m; }
        if (lo < count && be64(d + hashes + (uint64_t)lo * 8) == L->hash) {
            const uint8_t *r = d + base + (uint64_t)lo * 16;
            L->o_off = be64(r); L->o_stored = be32(r + 8); L->o_size = be32(r + 12); found = 1;
        }
    } while (0);
    free(d); CloseHandle(f);
    return found;
}

static void rekey(Loose *L, const char *key) { snprintf(L->key, sizeof L->key, "%s", key); L->hash = fnv64(L->key); }

// Pacotes de mod costumam omitir "PC": AUDIO\\STREAMS\\... existe no jogo como AUDIO\\PC\\STREAMS\\... (verificado no índice: 62 de 62).
static void alias_audio(int apply) {
    for (int i = 0; i < g_count; i++) {
        Loose *L = &g_files[i]; char k[512];
        if (apply && !L->have_orig && !strncmp(L->key, "AUDIO\\", 6) && strncmp(L->key, "AUDIO\\PC\\", 9)) {
            snprintf(k, sizeof k, "AUDIO\\PC\\%s", L->key + 6); rekey(L, k); L->aliased = 1;
        } else if (!apply && L->aliased && !L->have_orig) {          // alias não achou nada: volta ao caminho do mod
            snprintf(k, sizeof k, "AUDIO\\%s", L->key + 9); rekey(L, k); L->aliased = 0;
        }
    }
}

static void scan_dats(const char *gamedir) {
    char pat[MAX_PATH * 2]; snprintf(pat, sizeof pat, "%s\\*.DAT", gamedir);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        char full[MAX_PATH * 2]; snprintf(full, sizeof full, "%s\\%s", gamedir, fd.cFileName);
        for (int i = 0; i < g_count; i++) {
            Loose *L = &g_files[i];
            if (L->have_orig) continue;
            if (lookup_in_dat(full, L)) {
                L->have_orig = 1; snprintf(L->o_arch, sizeof L->o_arch, "%.60s", fd.cFileName);
                report("original %s%s em %s: off=%llx stored=%u size=%u", L->key, L->aliased ? " (alias PC)" : "", fd.cFileName, (unsigned long long)L->o_off, L->o_stored, L->o_size);
            }
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

static void load_originals(const char *gamedir) {
    scan_dats(gamedir);
    alias_audio(1);
    int tentativas = 0; for (int i = 0; i < g_count; i++) tentativas += g_files[i].aliased;
    if (tentativas) { report("alias AUDIO -> AUDIO\\PC para %d arquivo(s) sem original", tentativas); scan_dats(gamedir); }
    alias_audio(0);
    for (int i = 0; i < g_count; i++) if (!g_files[i].have_orig) report("sem record original em nenhum DAT: %s", g_files[i].key);
}

// Diagnóstico: onde está o hash (BE e LE) em qualquer região legível; mostra região e contexto.
static void diag_scan(void) {
    SYSTEM_INFO si; GetSystemInfo(&si);
    uint8_t *p = (uint8_t *)si.lpMinimumApplicationAddress, *end = (uint8_t *)si.lpMaximumApplicationAddress;
    HANDLE me = GetCurrentProcess();
    uint8_t *copy = VirtualAlloc(NULL, CHUNK, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!copy || !g_count) return;
    int shown = 0, shown2 = 0, hitsBE = 0, hitsLE = 0; size_t scanned = 0;
    uint64_t want[MAX_FILES];
    for (int i = 0; i < g_count; i++) want[i] = g_files[i].hash;
    while (p < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery(p, &mbi, sizeof mbi)) break;
        uint8_t *base = mbi.BaseAddress; size_t sz = mbi.RegionSize;
        int ok = mbi.State == MEM_COMMIT && mbi.Type != MEM_IMAGE && !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS));
        for (size_t start = 0; ok && start < sz; start += CHUNK) {
            size_t len = sz - start < CHUNK ? sz - start : CHUNK; SIZE_T got = 0;
            if (!ReadProcessMemory(me, base + start, copy, len, &got) || got != len) continue;
            scanned += len;
            for (size_t o = 0; o + 8 <= len; o += 4) {
                uint64_t raw; memcpy(&raw, copy + o, 8);           // LE nativo
                uint64_t be = be64(copy + o);
                for (int j = 0; j < g_diag_n && j < 4; j++) {
                    uint8_t pat[8]; int kind = 0;
                    uint32_t st = g_diag_st[j], rsz = g_diag_sz[j];
                    if (memcmp(copy + o, &st, 4) == 0 && memcmp(copy + o + 4, &rsz, 4) == 0) kind = 1;                       // stored,size LE
                    else { put_be32(pat, st); put_be32(pat + 4, rsz); if (!memcmp(copy + o, pat, 8)) kind = 2; }               // BE
                    if (kind && shown2++ < 20) {
                        char ctx[200] = ""; size_t a = o >= 24 ? o - 24 : 0;
                        for (size_t k = 0; k < 56 && a + k < len; k++) snprintf(ctx + strlen(ctx), sizeof ctx - strlen(ctx), "%02x", copy[a + k]);
                        report("DIAG RECORD %s stored=%u size=%u em %p (regiao %p tipo %lx) ctx-24..+32: %s", kind == 1 ? "LE" : "BE", st, rsz,
                               base + start + o, base, (unsigned long)mbi.Type, ctx);
                    }
                }
                for (int i = 0; i < g_count; i++) {
                    int isle = raw == want[i], isbe = be == want[i];
                    if (!isle && !isbe) continue;
                    hitsBE += isbe; hitsLE += isle;
                    if (shown++ < 24) {
                        char ctx[200] = ""; size_t a = o >= 32 ? o - 32 : 0;
                        for (size_t k = 0; k < 64 && a + k < len; k++) snprintf(ctx + strlen(ctx), sizeof ctx - strlen(ctx), "%02x", copy[a + k]);
                        report("DIAG %s %s em %p (regiao %p +%zuKB tipo %lx prot %lx) ctx-32..+32: %s", isbe ? "BE" : "LE",
                               g_files[i].key, base + start + o, base, sz >> 10,
                               (unsigned long)mbi.Type, (unsigned long)mbi.Protect, ctx);
                    }
                }
            }
        }
        p = base + sz;
    }
    report("DIAG varredura: %zu MB lidos, hits BE=%d LE=%d", scanned >> 20, hitsBE, hitsLE);
    VirtualFree(copy, 0, MEM_RELEASE);
}

static int scan_memory(void) {
    SYSTEM_INFO si; GetSystemInfo(&si);
    uint8_t *p = (uint8_t *)si.lpMinimumApplicationAddress, *end = (uint8_t *)si.lpMaximumApplicationAddress;
    HANDLE me = GetCurrentProcess();
    uint8_t *copy = VirtualAlloc(NULL, CHUNK, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!copy) return 0;
    static uint8_t pat[256][16];           // estático (imagem do DLL): a varredura não olha MEM_IMAGE, então não troca o próprio padrão
    int n = g_count < 256 ? g_count : 256;
    for (int i = 0; i < g_count; i++)                  // faixa virtual para todos (o resolvedor serve também os que passam de 256)
        if (!g_files[i].vbase) { static uint64_t next = FAKE_BASE; g_files[i].vbase = next; next += (g_files[i].len + FAKE_ALIGN - 1) & ~(FAKE_ALIGN - 1); }
    for (int i = 0; i < n; i++) {
        memcpy(pat[i], &g_files[i].o_off, 8); memcpy(pat[i] + 8, &g_files[i].o_stored, 4); memcpy(pat[i] + 12, &g_files[i].o_size, 4);
    }
    enum { TAB = 1024 }; static int16_t tab[TAB];             // endereçamento aberto: índice do padrão ou -1 (n <= 256, carga <= 25%)
    memset(tab, -1, sizeof tab);
    for (int i = 0; i < n; i++) { if (!g_files[i].have_orig) continue; uint64_t w; memcpy(&w, pat[i], 8);
        unsigned sl = (unsigned)((w * 0x9E3779B97F4A7C15ULL) >> 54); while (tab[sl] >= 0) sl = (sl + 1) & (TAB - 1); tab[sl] = (int16_t)i; }
    int total = 0;
    while (p < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery(p, &mbi, sizeof mbi)) break;
        uint8_t *base = mbi.BaseAddress; size_t sz = mbi.RegionSize;
        int ok = mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE && !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
                 (mbi.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE)) && sz >= 256 * 1024 &&
                 !(copy >= base && copy < base + sz);                    // não varre o próprio buffer de cópia
        for (size_t start = 0; ok && start < sz; start += CHUNK - 16) {
            size_t len = sz - start < CHUNK ? sz - start : CHUNK; SIZE_T got = 0;
            if (!ReadProcessMemory(me, base + start, copy, len, &got) || got != len) continue;
            for (size_t o = 0; o + 16 <= len; o += 4) {              // pelo u64 do offset, via tabela hash (era O(posicoes x arquivos))
                uint64_t w0; memcpy(&w0, copy + o, 8);
                if (!w0) continue;
                for (unsigned sl = (unsigned)((w0 * 0x9E3779B97F4A7C15ULL) >> 54); tab[sl] >= 0; sl = (sl + 1) & (TAB - 1)) {
                    int i = tab[sl];
                    if (!g_files[i].have_orig || memcmp(copy + o, pat[i], 16)) continue;
                    uint8_t rec[16]; uint64_t voff = g_files[i].vbase; uint32_t l = g_files[i].len;   // flags 0 = sem compressão
                    memcpy(rec, &voff, 8); memcpy(rec + 8, &l, 4); memcpy(rec + 12, &l, 4);
                    SIZE_T w = 0; uint8_t *at = base + start + o;
                    if (WriteProcessMemory(me, at, rec, 16, &w) && w == 16) {
                        report("troca %s em %p (regiao %p): %llx/%u/%u -> %llx/%u/%u", g_files[i].key, at, base,
                               (unsigned long long)g_files[i].o_off, g_files[i].o_stored, g_files[i].o_size, (unsigned long long)voff, l, l);
                        g_files[i].patched++; g_files[i].memswap++; total++;
                        memset(copy + o, 0, 16);
                    } else report("escrita falhou em %p (%s)", at, g_files[i].key);
                }
            }
            if (start + len >= sz) break;
        }
        p = base + sz;
    }
    VirtualFree(copy, 0, MEM_RELEASE);
    return total;
}

// ---------- 3. desvio de leitura ----------
typedef BOOL (WINAPI *ReadFile_t)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
typedef BOOL (WINAPI *SetFilePointerEx_t)(HANDLE, LARGE_INTEGER, PLARGE_INTEGER, DWORD);
typedef HANDLE (WINAPI *CreateFileW_t)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static CreateFileW_t real_CreateFileW;

static HANDLE WINAPI hk_CreateFileW(LPCWSTR n, DWORD a, DWORD sh, LPSECURITY_ATTRIBUTES sa, DWORD d, DWORD f, HANDLE t) {
    HANDLE h = real_CreateFileW(n, a, sh, sa, d, f, t);
    static int logged;
    if (n && (wcsstr(n, L".DAT") || wcsstr(n, L".dat") || wcsstr(n, L".hdr")) && logged++ < 60)
        report("CreateFileW %ls flags=%lx -> %p", n, (unsigned long)f, h);
    return h;
}
static void diag_read(HANDLE h, uint64_t pos, DWORD n, const char *kind) {
    InterlockedIncrement(&g_bigreads);
    for (int i = 0; i < g_diag_n; i++)
        if (pos == g_diag_off[i] || (pos < g_diag_off[i] && pos + n > g_diag_off[i]))
            { InterlockedIncrement(&g_diaghits); report("DIAG leitura %s h=%p pos=%llx n=%u cobre offset conhecido %llx", kind, h, (unsigned long long)pos, n, (unsigned long long)g_diag_off[i]); }
}
static ReadFile_t real_ReadFile;
static SetFilePointerEx_t real_SetFilePointerEx;

static struct { HANDLE h; uint64_t pos; } g_vcur[MAX_VCUR];
static CRITICAL_SECTION g_lock;

static uint64_t *vcur_get(HANDLE h, int create) {
    int freei = -1;
    for (int i = 0; i < MAX_VCUR; i++) {
        if (g_vcur[i].h == h) return &g_vcur[i].pos;
        if (!g_vcur[i].h && freei < 0) freei = i;
    }
    if (create && freei >= 0) { g_vcur[freei].h = h; return &g_vcur[freei].pos; }
    return NULL;
}
static void vcur_drop(HANDLE h) {
    for (int i = 0; i < MAX_VCUR; i++) if (g_vcur[i].h == h) { g_vcur[i].h = NULL; return; }
}

static Loose *find_virtual(uint64_t pos) {
    for (int i = 0; i < g_count; i++)
        if (g_files[i].patched && pos >= g_files[i].vbase && pos < g_files[i].vbase + g_files[i].len) return &g_files[i];
    return NULL;
}

static BOOL WINAPI hk_SetFilePointerEx(HANDLE h, LARGE_INTEGER d, PLARGE_INTEGER np, DWORD m) {
    EnterCriticalSection(&g_lock);
    if (m == FILE_BEGIN && (uint64_t)d.QuadPart >= FAKE_BASE) { *vcur_get(h, 1) = (uint64_t)d.QuadPart; }
    else if (m == FILE_BEGIN || m == FILE_END) vcur_drop(h);
    else if (m == FILE_CURRENT) { uint64_t *c = vcur_get(h, 0); if (c) *c += d.QuadPart; }
    LeaveCriticalSection(&g_lock);
    return real_SetFilePointerEx(h, d, np, m);
}

static BOOL WINAPI hk_ReadFile(HANDLE h, LPVOID buf, DWORD n, LPDWORD got, LPOVERLAPPED ov) {
    InterlockedIncrement(&g_reads);
    uint64_t pos = 0; int virt = 0; uint64_t *cur = NULL;
    if (ov) { pos = ((uint64_t)ov->OffsetHigh << 32) | ov->Offset; virt = pos >= FAKE_BASE; }
    else {
        EnterCriticalSection(&g_lock);
        cur = vcur_get(h, 0);
        if (cur && *cur >= FAKE_BASE) { pos = *cur; virt = 1; }
        LeaveCriticalSection(&g_lock);
    }
    if (!virt) {
        if (g_diag_n && n >= 1024) {
            uint64_t dp = 0; int have = 0;
            if (ov) { dp = ((uint64_t)ov->OffsetHigh << 32) | ov->Offset; have = 1; }
            else { LARGE_INTEGER z = {0}, cur; if (real_SetFilePointerEx(h, z, &cur, FILE_CURRENT)) { dp = (uint64_t)cur.QuadPart; have = 1; } }
            if (have) diag_read(h, dp, n, ov ? "overlapped" : "sync");
        }
        return real_ReadFile(h, buf, n, got, ov);
    }

    InterlockedIncrement(&g_vreads);
    Loose *L = find_virtual(pos);
    DWORD copied = 0;
    if (L) {
        uint64_t rel = pos - L->vbase;
        copied = (DWORD)((L->len - rel) < n ? (L->len - rel) : n);
        memcpy(buf, L->data + rel, copied);
    }
    static int logged;
    if (logged++ < 64) report("read virtual h=%p pos=%llx n=%u -> %u (%s) %s", h, (unsigned long long)pos, n, copied,
                              L ? L->key : "fora", ov ? "overlapped" : "sync");
    if (ov) {
        ov->Internal = 0; ov->InternalHigh = copied;       // STATUS_SUCCESS
        if (ov->hEvent) SetEvent(ov->hEvent);
        if (got) *got = copied;
        return TRUE;
    }
    EnterCriticalSection(&g_lock);
    if (cur) {
        *cur += copied;
        LARGE_INTEGER li; li.QuadPart = (LONGLONG)*cur;
        real_SetFilePointerEx(h, li, NULL, FILE_BEGIN);
    }
    LeaveCriticalSection(&g_lock);
    if (got) *got = copied;
    return TRUE;
}

static DWORD WINAPI stats(void *u) {
    (void)u; LONG la = -1, lb = -1, lc = -1;
    for (;;) { Sleep(3000);
        if (g_reads != la || g_bigreads != lb || g_diaghits != lc) {
            report("stats: ReadFile=%ld (>=1KB %ld) leituras em offsets conhecidos=%ld virtuais=%ld", g_reads, g_bigreads, g_diaghits, g_vreads);
            la = g_reads; lb = g_bigreads; lc = g_diaghits; } }
    return 0;
}

// ---------- 4. caminhos novos (sem record original) ----------
// Resolvedor do motor: char f(mgr, NameRef *caminho, uint8_t record[16], void **dat, int *slot). NameRef: ptr +0, comprimento+NUL (short) +10.
typedef struct { const char *p; uint16_t a, n; } NameRef;
typedef char (*Resolve_t)(void *, NameRef *, uint8_t *, void **, int *);
typedef uint64_t (*HashFn_t)(NameRef *);
#define RVA_RESOLVE 0x33f7ac0ULL
#define RVA_HASH 0xe9580ULL
static const uint8_t RESOLVE_PROLOGUE[13] = {0x4c, 0x89, 0x4c, 0x24, 0x20, 0x4c, 0x89, 0x44, 0x24, 0x18, 0x53, 0x56, 0x57};
static Resolve_t real_resolve; static HashFn_t g_hashfn;
static int g_orig_override; static void *volatile g_donor; static volatile LONG g_new_calls;

static int orig_entry_lookup(uint64_t hash, uint8_t rec[16], int *index) {
    for (int i = 0; i < g_count; i++) {
        if (!g_files[i].have_orig || g_files[i].hash != hash || !g_files[i].vbase) continue;
        uint64_t voff = g_files[i].vbase; uint32_t l = g_files[i].len;
        memcpy(rec, &voff, 8); memcpy(rec + 8, &l, 4); memcpy(rec + 12, &l, 4);
        if (index) *index = i;
        return 1;
    }
    return 0;
}

// Procura um arquivo solto sem original com esse hash; preenche o record bruto virtual {vbase, len, len}. 1 = achou.
static int new_entry_lookup(uint64_t hash, uint8_t rec[16], int *index) {
    for (int i = 0; i < g_count; i++) {
        if (g_files[i].have_orig || g_files[i].hash != hash || !g_files[i].vbase) continue;
        uint64_t voff = g_files[i].vbase; uint32_t l = g_files[i].len;
        memcpy(rec, &voff, 8); memcpy(rec + 8, &l, 4); memcpy(rec + 12, &l, 4);
        if (index) *index = i;
        return 1;
    }
    return 0;
}

static char hk_resolve(void *mgr, NameRef *path, uint8_t *rec, void **dat, int *slot) {
    char r = real_resolve(mgr, path, rec, dat, slot);
    if (r) {                                              // o jogo achou: guarda um DAT do vetor principal como "doador"
        if (dat && *dat && (!slot || *slot == 0) && !g_donor) { g_donor = *dat; report("doador de DAT %p (base +0x130 = %llx)", *dat, (unsigned long long)*(uint64_t *)((uint8_t *)*dat + 0x130)); }
        if (path && path->p && rec && g_orig_override) {    // arquivo solto COM original: garante o record virtual mesmo se a varredura de RAM não o achou (DLC montado depois)
            int idx; uint8_t vr[16];
            if (orig_entry_lookup(g_hashfn(path), vr, &idx)) {
                memcpy(rec, vr, 16); g_files[idx].patched++;
                if (InterlockedIncrement((volatile LONG *)&g_files[idx].hits) == 1 && !g_files[idx].memswap) report("servido pelo resolvedor (RAM nao trocada): %s record virtual %llx/%u", g_files[idx].key, (unsigned long long)g_files[idx].vbase, g_files[idx].len);
            }
        }
        return r;
    }
    if (!g_donor || !path || !path->p || !dat) return 0;
    int idx; uint8_t nr[16];
    if (!new_entry_lookup(g_hashfn(path), nr, &idx)) return 0;
    memcpy(rec, nr, 16); *dat = g_donor; if (slot) *slot = 0;
    if (InterlockedIncrement((volatile LONG *)&g_files[idx].hits) == 1) report("novo servido: %s (%.200s) record virtual %llx/%u", g_files[idx].key, path->p, (unsigned long long)g_files[idx].vbase, g_files[idx].len);
    InterlockedIncrement(&g_new_calls);
    return 1;
}

static int install_new_entries(void) {
    int n = 0, withorig = 0; for (int i = 0; i < g_count; i++) { if (!g_files[i].have_orig) n++; else withorig++; }
    if (!n && !withorig) return 0;
    uint8_t *base = (uint8_t *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    if (RVA_RESOLVE + sizeof RESOLVE_PROLOGUE > nt->OptionalHeader.SizeOfImage || RVA_HASH + 16 > nt->OptionalHeader.SizeOfImage) {
        report("resolvedor: exe com %lu bytes de imagem, menor que exe+%llx; caminhos novos desligados", (unsigned long)nt->OptionalHeader.SizeOfImage, RVA_RESOLVE); return 0; }
    if (memcmp(base + RVA_RESOLVE, RESOLVE_PROLOGUE, sizeof RESOLVE_PROLOGUE)) { report("resolvedor: prologo inesperado em exe+%llx, caminhos novos desligados", RVA_RESOLVE); return 0; }
    g_hashfn = (HashFn_t)(base + RVA_HASH);
    MH_STATUS st = MH_CreateHook(base + RVA_RESOLVE, hk_resolve, (void **)&real_resolve);
    report("resolvedor exe+%llx hook=%d, %d arquivo(s) novo(s), %d com original", RVA_RESOLVE, st, n, withorig);
    if (st != MH_OK) return 0;
    g_orig_override = 1;
    for (int i = 0; i < g_count; i++) if (!g_files[i].have_orig) g_files[i].patched = 1;   // find_virtual passa a servir a faixa virtual
    return n ? n : withorig;
}

// ---------- init ----------
static DWORD WINAPI init(void *unused) {
    (void)unused;
    char exe[MAX_PATH]; GetModuleFileNameA(NULL, exe, MAX_PATH);
    char *s = strrchr(exe, '\\'); if (s) *s = 0;
    char root[MAX_PATH * 2]; snprintf(root, sizeof root, "%s\\DatLoader", exe);
    report("start, pasta %s", root);
    scan_dir(root, "");
    report("%d arquivos soltos", g_count);
    if (!g_count) return 0;
    InitializeCriticalSection(&g_lock);
    for (int i = 0; i < g_count; i++) report("  %s hash %016llx %u bytes", g_files[i].key, (unsigned long long)g_files[i].hash, g_files[i].len);

    if (MH_Initialize() != MH_OK) { report("MH_Initialize falhou"); return 0; }
    HMODULE k = GetModuleHandleA("kernel32.dll");
    MH_STATUS a = MH_CreateHook(GetProcAddress(k, "ReadFile"), hk_ReadFile, (void **)&real_ReadFile);
    MH_STATUS b = MH_CreateHook(GetProcAddress(k, "SetFilePointerEx"), hk_SetFilePointerEx, (void **)&real_SetFilePointerEx);
    MH_STATUS c = MH_CreateHook(GetProcAddress(k, "CreateFileW"), hk_CreateFileW, (void **)&real_CreateFileW);
    report("hooks ReadFile=%d SetFilePointerEx=%d CreateFileW=%d", a, b, c);
    { char dp[MAX_PATH * 2]; snprintf(dp, sizeof dp, "%s\\DatLoader.diag", exe); FILE *df = fopen(dp, "r"); char ln[600];
      while (df && fgets(ln, sizeof ln, df) && g_diag_n < 64) { unsigned long long o = 0; unsigned st = 0, sz = 0; if (sscanf(ln, "%llx %u %u", &o, &st, &sz) >= 1) { g_diag_off[g_diag_n] = o; g_diag_st[g_diag_n] = st; g_diag_sz[g_diag_n] = sz; g_diag_n++; } }
      if (df) { fclose(df); report("diag: %d offsets conhecidos", g_diag_n); } }

    // Primeiro o índice (antes de o jogo pedir os arquivos), depois liga os desvios.
    load_originals(exe);
    DWORD t0 = GetTickCount();
    int n = scan_memory();
    report("varredura: %d records trocados em %lu ms", n, GetTickCount() - t0);
    int fresh = install_new_entries();
    for (int i = 0; i < g_count; i++)
        if (!g_files[i].patched) report("NÃO ACHADO no índice: %s", g_files[i].key);
    if (!n) diag_scan();
    if (n || g_diag_n || fresh) { MH_EnableHook(MH_ALL_HOOKS); report("desvios ativos (%s)", n ? "troca" : fresh ? "so caminhos novos" : "so diagnostico"); CloseHandle(CreateThread(NULL, 0, stats, NULL, 0, NULL)); }
    return 0;
}

#ifndef DATLOADER_TEST
BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID res) {
    (void)res;
    if (reason == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(inst); CloseHandle(CreateThread(NULL, 0, init, NULL, 0, NULL)); }
    return TRUE;
}
#endif
