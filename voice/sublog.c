/* Every subtitle string the UI receives (exe+0x29b07c0, build 11152800): log it, and rename the
 * speaker when scripts/subname.txt has a line "Speaker=New name" (reread for every subtitle).
 * Subtitles read "~7Speaker:~~ line". Output: scripts/sublog.log, at most 2000 lines. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WRITER_RVA 0x29b07c0
#define STOLEN 16 /* push rbx; sub rsp; mov rax,[rcx+68]; mov rbx,rcx; test rax -- position independent */
static const unsigned char prologue[STOLEN] = {
    0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x68,0x48,0x8b,0xd9,0x48,0x85,0xc0};

struct subtitle { int box, pad; const char *text; };
typedef void (*writer_fn)(void *, struct subtitle *);
static writer_fn original;
static FILE *out;
static volatile LONG lines;

static void say(const char *what) {
    if (out) { fprintf(out, "%lu %s\n", GetTickCount(), what); fflush(out); }
}

static void jump(unsigned char *at, const void *to) {
    static const unsigned char op[6] = {0xff,0x25,0,0,0,0}; /* jmp [rip] */
    memcpy(at, op, sizeof op);
    memcpy(at + sizeof op, &to, sizeof to);
}

/* Rule "Speaker=Name|<hex entity>": the Customizer records the player entity it loaded the character into, so
 * the name stops applying when another character becomes the player. No "|", or no Script Hook: always applies. */
static uint64_t (*current_player)(void);
static void bind_player(void) {
    if (current_player) return;
    HMODULE hook = GetModuleHandleA("ScriptHookLSWSS.dll");
    if (hook) current_player = (uint64_t (*)(void))(void *)GetProcAddress(hook, "GetPlayerEntity");
}
static int entity_matches(char *name) {
    char *bar = strchr(name, '|');
    if (!bar) return 1;
    *bar++ = 0;
    bind_player();
    if (!current_player) return 1;
    unsigned long long wanted = strtoull(bar, NULL, 16);
    return !wanted || wanted == (unsigned long long)current_player();
}

/* Writes the renamed subtitle to out and returns 1; 0 leaves the game's text alone. */
static int rename_speaker(const char *text, const char *rules, char *result, size_t size) {
    FILE *f = fopen(rules, "r");
    char line[160];
    int changed = 0;
    if (!f) return 0;
    while (!changed && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *name = strchr(line, '=');
        if (!name || name == line || !name[1]) continue;
        *name++ = 0;
        if (!entity_matches(name)) continue;
        size_t n = strlen(line);
        /* "~" would be read as a formatting code by the game. */
        if (strchr(name, '~') || strncmp(text, "~7", 2) || strncmp(text + 2, line, n) ||
            strncmp(text + 2 + n, ":~~", 3)) continue;
        changed = snprintf(result, size, "~7%s%s", name, text + 2 + n) < (int)size;
    }
    fclose(f);
    return changed;
}

static const char *rules_path = "scripts/subname.txt";
/* The widget may keep the pointer for a while: rotate instead of reusing one buffer. */
static char renamed[16][1200];
static volatile LONG next_buffer;

static void detour(void *self, struct subtitle *event) {
    struct subtitle copy;
    SIZE_T got;
    char text[400] = {0};
    if (InterlockedIncrement(&lines) <= 2000 &&
        ReadProcessMemory(GetCurrentProcess(), event, &copy, sizeof copy, &got)) {
        /* Shrink the read when the string ends close to an unmapped page. */
        for (size_t n = sizeof text - 1; n >= 8; n /= 2)
            if (ReadProcessMemory(GetCurrentProcess(), copy.text, text, n, &got)) break;
        for (char *p = text; *p; p++)
            if (*p == '\n' || *p == '\r') *p = '|';
        if (out) {
            fprintf(out, "%lu widget=%p box=%d text=[%s]\n", GetTickCount(), self, copy.box, text);
            fflush(out);
        }
    }
    char full[1024] = {0};
    if (ReadProcessMemory(GetCurrentProcess(), event, &copy, sizeof copy, &got)) {
        for (size_t n = sizeof full - 1; n >= 8; n /= 2)
            if (ReadProcessMemory(GetCurrentProcess(), copy.text, full, n, &got)) break;
        /* A string that filled the buffer is cut: never replace it. */
        char *buffer = renamed[InterlockedIncrement(&next_buffer) & 15];
        if (strlen(full) < sizeof full - 1 && rename_speaker(full, rules_path, buffer, sizeof renamed[0])) {
            struct subtitle changed = copy;
            changed.text = buffer;
            say("renamed");
            original(self, &changed);
            return;
        }
    }
    original(self, event);
}

/* Refuses, changing nothing, when the bytes are not the expected ones. */
static int install(unsigned char *target) {
    if (memcmp(target, prologue, STOLEN)) return 0;
    unsigned char *copy = VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    DWORD old;
    if (!copy) return 0;
    memcpy(copy, target, STOLEN);
    jump(copy + STOLEN, target + STOLEN);
    original = (writer_fn)(void *)copy;
    if (!VirtualProtect(target, STOLEN, PAGE_EXECUTE_READWRITE, &old)) return 0;
    jump(target, (const void *)detour);
    memset(target + 14, 0x90, STOLEN - 14);
    VirtualProtect(target, STOLEN, old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, STOLEN);
    return 1;
}

#ifndef SUBLOG_TEST
BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID unused) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);
    out = fopen("scripts/sublog.log", "w");
    say("loaded");
    unsigned char *game = (unsigned char *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (void *)(game + ((IMAGE_DOS_HEADER *)game)->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != 0x641b2456) say("refused: other game build");
    else say(install(game + WRITER_RVA) ? "hook installed" : "refused: unexpected bytes");
    return TRUE;
}
#endif
