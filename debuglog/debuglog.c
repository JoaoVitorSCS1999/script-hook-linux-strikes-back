/* LSWSSDebugLog.dll: a ScriptHook script that only observes, and writes ScriptHookDebug.log in the game
 * folder. It never calls GetAsyncKeyState (that would swallow the presses the other mods wait for).
 * Private globals are read only when the module's build date matches the one they were found in.
 */
#include <windows.h>
#include <psapi.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define HOOK_STAMP 0x64dab915u
#define JET_STAMP 0x62996574u
#define CUSTOM_STAMP 0x629a93a9u
#define BASE_VA 0x180000000ull

static FILE *out;
static CRITICAL_SECTION lock;

static void say(const char *fmt, ...) {
    SYSTEMTIME t;
    va_list ap;
    EnterCriticalSection(&lock);
    GetLocalTime(&t);
    fprintf(out, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_start(ap, fmt);
    vfprintf(out, fmt, ap);
    va_end(ap);
    fputc('\n', out);
    fflush(out);
    LeaveCriticalSection(&lock);
}

static int peek(uint64_t addr, void *dst, size_t n) {
    SIZE_T got = 0;
    return addr > 0x10000 && ReadProcessMemory(GetCurrentProcess(), (void *)addr, dst, n, &got) && got == n;
}
static uint64_t q(uint64_t addr) { uint64_t v = 0; peek(addr, &v, 8); return v; }
static uint32_t d(uint64_t addr) { uint32_t v = 0; peek(addr, &v, 4); return v; }

static uint32_t stamp_of(HMODULE m) {
    uint32_t pe = d((uint64_t)m + 0x3c);
    return d((uint64_t)m + pe + 8);
}

/* "module+0x1234", or the raw address when no module holds it. */
static void where(uint64_t a, char *dst, size_t n) {
    HMODULE m = NULL;
    char path[MAX_PATH];
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)a, &m) && m && GetModuleFileNameA(m, path, sizeof path)) {
        const char *name = strrchr(path, '\\');
        snprintf(dst, n, "%s+0x%llx", name ? name + 1 : path, (unsigned long long)(a - (uint64_t)m));
    } else {
        snprintf(dst, n, "0x%llx", (unsigned long long)a);
    }
}

/* First-chance access violations whose code or callers are in the hook or a mod. */
static int ours(const char *s) {
    return strstr(s, "ScriptHook") || strstr(s, "Customizer") || strstr(s, "JetPack");
}
static LONG CALLBACK on_exception(EXCEPTION_POINTERS *e) {
    static LONG count;
    EXCEPTION_RECORD *r = e->ExceptionRecord;
    CONTEXT *c = e->ContextRecord;
    char at[300], frames[12][300];
    int n = 0, mine;
    if (r->ExceptionCode != EXCEPTION_ACCESS_VIOLATION && r->ExceptionCode != EXCEPTION_ILLEGAL_INSTRUCTION)
        return EXCEPTION_CONTINUE_SEARCH;
    where((uint64_t)r->ExceptionAddress, at, sizeof at);
    mine = ours(at) != 0;
    for (uint64_t sp = c->Rsp; sp < c->Rsp + 0x1000 && n < 12; sp += 8) {
        char w[300];
        where(q(sp), w, sizeof w);
        if (ours(w)) { strcpy(frames[n++], w); mine = 1; }
    }
    if (!mine || InterlockedIncrement(&count) > 20)
        return EXCEPTION_CONTINUE_SEARCH;
    say("EXCEPTION 0x%08lx at %s, address 0x%llx, rax=%llx rcx=%llx rdx=%llx", r->ExceptionCode, at,
        r->NumberParameters > 1 ? (unsigned long long)r->ExceptionInformation[1] : 0ull,
        c->Rax, c->Rcx, c->Rdx);
    for (int i = 0; i < n; i++)
        say("    stack: %s", frames[i]);
    return EXCEPTION_CONTINUE_SEARCH;
}

static LRESULT CALLBACK on_key(int code, WPARAM wp, LPARAM lp) {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    if (code == HC_ACTION && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN) && pid == GetCurrentProcessId()) {
        KBDLLHOOKSTRUCT *k = (KBDLLHOOKSTRUCT *)lp;
        static DWORD last;
        static ULONGLONG when;
        if (k->vkCode != last || GetTickCount64() - when > 300) /* skip auto-repeat */
            say("key down vk=0x%02lx", k->vkCode);
        last = k->vkCode;
        when = GetTickCount64();
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

static DWORD WINAPI keys(LPVOID unused) {
    MSG msg;
    if (!SetWindowsHookExA(WH_KEYBOARD_LL, on_key, GetModuleHandleA(NULL), 0))
        say("keyboard hook failed, error %lu", GetLastError());
    while (GetMessageA(&msg, NULL, 0, 0) > 0)
        DispatchMessageA(&msg);
    return 0;
}

/* The texts the hook draws are the mods' open menus. Log them whenever they change. */
static void menus(uint64_t hook) {
    static char before[4096];
    char now[4096] = "";
    uint64_t beg = q(hook + 0x5d180), end = q(hook + 0x5d188);
    for (uint64_t a = beg; a < end && a < beg + 64 * 0x150; a += 0x150) {
        char s[96] = "";
        uint64_t len = q(a + 16), cap = q(a + 24);
        if (len >= sizeof s || !peek(cap < 16 ? a : q(a), s, (size_t)len))
            continue;
        int selected = d(a + 0x34) != 255 || d(a + 0x38) != 255; /* not plain white */
        size_t used = strlen(now);
        snprintf(now + used, sizeof now - used, "%s%s%s", used ? " | " : "", selected ? "*" : "", s);
    }
    if (strcmp(now, before)) {
        strcpy(before, now);
        say("menu: %s", now[0] ? now : "(closed)");
    }
}

#define WATCH(label, value)                                                        \
    do {                                                                           \
        static uint64_t old = ~0ull;                                               \
        uint64_t v = (value);                                                      \
        if (v != old) say(label " = 0x%llx", (unsigned long long)(old = v));        \
    } while (0)

static DWORD WINAPI watch(LPVOID unused) {
    int told_hook = 0;
    for (;; Sleep(100)) {
        HMODULE hook = GetModuleHandleA("ScriptHookLSWSS.dll");
        HMODULE custom = GetModuleHandleA("CharacterCustomizer.dll");
        HMODULE jet = GetModuleHandleA("LSWSSJetPackMod.dll");
        if (!told_hook && hook) {
            told_hook = 1;
            say("modules: hook=%p (stamp %08x) customizer=%p (stamp %08x) jetpack=%p (stamp %08x)", (void *)hook,
                stamp_of(hook), (void *)custom, custom ? stamp_of(custom) : 0, (void *)jet, jet ? stamp_of(jet) : 0);
        }
        if (hook && stamp_of(hook) == HOOK_STAMP) {
            uint64_t h = (uint64_t)hook;
            WATCH("draw hook installed (Present)", q(h + 0x5d0b0) != 0);
            WATCH("player entity", q(h + 0x5cf40));
            menus(h);
        }
        if (custom && stamp_of(custom) == CUSTOM_STAMP) {
            uint64_t c = (uint64_t)custom;
            WATCH("customizer: creator state (0 idle, 1 near, 2 inside, 3 leaving)", d(c + 0x35f60));
            WATCH("customizer: creator menu", q(c + 0x36340));
            WATCH("customizer: typing a name", d(c + 0x35160) & 0xff);
        }
        if (jet && stamp_of(jet) == JET_STAMP) {
            uint64_t j = (uint64_t)jet;
            WATCH("jetpack: infinite flying", d(j + 0xf98c) & 0xff);
            WATCH("jetpack: OnEnter hook installs", d(j + 0xf988));
        }
    }
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
    HMODULE pin;
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(self);
    /* The hook's reload key unloads scripts; this one must stay while its threads run. */
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCSTR)DllMain, &pin);
    InitializeCriticalSection(&lock);
    DeleteFileA("ScriptHookDebug.old.log");
    MoveFileA("ScriptHookDebug.log", "ScriptHookDebug.old.log");
    out = fopen("ScriptHookDebug.log", "w");
    if (!out)
        return TRUE;
    say("debug log started");
    AddVectoredExceptionHandler(1, on_exception);
    CloseHandle(CreateThread(NULL, 0, watch, NULL, 0, NULL));
    CloseHandle(CreateThread(NULL, 0, keys, NULL, 0, NULL));
    return TRUE;
}
