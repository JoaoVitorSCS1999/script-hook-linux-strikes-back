/* Swap character reactions at play time (build 11152800).
 * Hooks the event playback function exe+0x2fd3170(system, emitter, AudioEvent*). The event name is the
 * char* at event+0xa0 (read from the running game). scripts/voiceswap.txt holds "DarthVader=GenMale1": VO_DarthVader_<action> then
 * plays VO_GenMale1_<action>, once that donor event has been played in this session.
 * "effect.DarthVader=Stormtrooper" also sets the game's DX_Helmet parameter on those sounds, the way
 * exe+0x4ba860 does for covered faces (CloneTrooper, FOTrooper, ScoutTrooper, Stormtrooper).
 * A donor that was never played is looked for in memory, and loaded through the Script Hook when
 * absent; it is used from the next time on. Each swap also logs whether the sound comes from the
 * player's entity tree. Output: scripts/voiceswap.log. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define PLAY_RVA 0x2fd3170
#define NAME 0xa0
#define STOLEN 14 /* mov rax,rsp; push rsi; push rdi; push r14; sub rsp,0xa0 */
static const unsigned char prologue[STOLEN] = {
    0x48,0x8b,0xc4,0x56,0x57,0x41,0x56,0x48,0x81,0xec,0xa0,0x00,0x00,0x00};

typedef void *(*play_fn)(void *, void *, void *, void *);
static play_fn original;
static FILE *out;
static CRITICAL_SECTION lock;
static const char *rules_path = "scripts/voiceswap.txt";

#define SEEN 1024
static struct { char name[72]; void *event; } seen[SEEN]; /* VO events played so far */
static int count, logged, calls;

static void say(const char *what, const char *detail) {
    if (out && logged++ < 4000) { fprintf(out, "%lu %s %s\n", GetTickCount(), what, detail); fflush(out); }
}

/* Basename without extension of the event's name, or "" when unreadable. */
static void event_name(void *event, char *name, size_t size) {
    char *text = NULL, buffer[200] = {0};
    SIZE_T got;
    name[0] = 0;
    if (!event || !ReadProcessMemory(GetCurrentProcess(), (char *)event + NAME, &text, sizeof text, &got))
        return;
    for (size_t n = sizeof buffer - 1; n >= 8; n /= 2)
        if (ReadProcessMemory(GetCurrentProcess(), text, buffer, n, &got)) break;
    for (const char *p = buffer; *p; p++)
        if ((unsigned char)*p < 32 || (unsigned char)*p > 126) return;
    char *base = buffer;
    for (char *p = buffer; *p; p++)
        if (*p == '/' || *p == '\\') base = p + 1;
    base[strcspn(base, ".")] = 0;
    snprintf(name, size, "%s", base);
}

#define OWNERS 4
static char owners[OWNERS][40]; /* actors the player's own reactions came from since the rules were last written */
static int owner_count;
static FILETIME rules_time;

static int is_owner(const char *actor, size_t len) {
    for (int i = 0; i < owner_count; i++)
        if (!_strnicmp(owners[i], actor, len) && !owners[i][len]) return 1;
    return 0;
}

/* "player" matches the player's own actors: a character switched in later keeps its voice. One character can use
 * several actors (a jump from GenMale4, a combat cry from Anakin), so every actor heard in the player's own
 * reactions counts, up to OWNERS of them. */
static int matches(const char *rule, const char *name) {
    const char *action = strchr(name + 3, '_');
    size_t n = strlen(rule);
    if (!action) return 0;
    if (_stricmp(rule, "player"))
        return !_strnicmp(name + 3, rule, n) && name + 3 + n == action;
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (GetFileAttributesExA(rules_path, GetFileExInfoStandard, &data) &&
        CompareFileTime(&data.ftLastWriteTime, &rules_time)) {
        rules_time = data.ftLastWriteTime;
        owner_count = 0;
    }
    size_t len = (size_t)(action - name - 3);
    if (len >= sizeof owners[0]) return 0;
    /* Only the character's own reactions identify an actor: a celebration or a shared line may come
     * from another actor through the player's emitter. */
    static const char *const own[] = {"Jump", "FallLand", "Combat", "Pain", "Death", "Hello",
                                      "EffortShrt", "EffortLng"};
    int known = 0;
    for (size_t i = 0; i < sizeof own / sizeof *own; i++)
        if (!_stricmp(action + 1, own[i])) known = 1;
    if (known && !is_owner(name + 3, len) && owner_count < OWNERS) {
        memcpy(owners[owner_count], name + 3, len);
        owners[owner_count][len] = 0;
        owner_count++;
        say("player voice is", owners[owner_count - 1]);
    }
    return is_owner(name + 3, len);
}

/* "VO_DarthVader_Jump" with rule DarthVader=GenMale1 -> "VO_GenMale1_Jump". */
static int donor_name(const char *name, char *donor, size_t size) {
    FILE *f = fopen(rules_path, "r");
    char line[120];
    int found = 0;
    if (!f) return 0;
    while (!found && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *to = strchr(line, '=');
        if (!to || to == line || !to[1]) continue;
        *to++ = 0;
        if (_strnicmp(name, "VO_", 3) || !_strnicmp(line, "effect.", 7) || !matches(line, name)) continue;
        found = snprintf(donor, size, "VO_%s%s", to, strchr(name + 3, '_')) < (int)size;
    }
    fclose(f);
    return found;
}

/* Engine functions: build a string object, and set a named parameter on a playing sound. */
#define STRING_RVA 0x2fae2e0
#define SET_RVA 0x2faea90
typedef void *(*string_fn)(void *, const char *);
typedef uint64_t (*set_fn)(void *, void *, void *);
static string_fn make_string;
static set_fn set_parameter;
static const char *effects[] = {"none", "CloneTrooper", "FOTrooper", "ScoutTrooper", "Stormtrooper"};
static uint64_t values[5][4], parameter[4]; /* string objects, built once on first use */
static int built[5], parameter_built;

/* "effect.DarthVader=Stormtrooper" -> index into effects, or -1. */
static int effect_for(const char *name) {
    FILE *f = fopen(rules_path, "r");
    char line[120];
    int found = -1;
    if (!f) return -1;
    while (found < 0 && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *value = strchr(line, '=');
        if (!value || _strnicmp(line, "effect.", 7)) continue;
        *value++ = 0;
        if (!line[7] || _strnicmp(name, "VO_", 3) || !matches(line + 7, name)) continue;
        for (int i = 0; i < 5; i++)
            if (!_stricmp(value, effects[i])) found = i;
    }
    fclose(f);
    return found;
}

static void apply_effect(void *instance, int effect) {
    if (!make_string || !set_parameter || !instance) return;
    EnterCriticalSection(&lock);
    if (!parameter_built) { make_string(parameter, "DX_Helmet"); parameter_built = 1; }
    if (!built[effect]) { make_string(values[effect], effects[effect]); built[effect] = 1; }
    void *handle = instance;
    uint64_t result = set_parameter(&handle, parameter, values[effect]);
    say((result & 0xff) ? "helmet accepted" : "helmet not on this sound", effects[effect]);
    LeaveCriticalSection(&lock);
}

static void event_name(void *event, char *name, size_t size);

/* ---- donor voices: find in memory, else ask the Script Hook to load them ---- */
#define EVENT_VTABLE_RVA 0x424f580
static uint64_t event_vtable;
#define QUEUE 32
static char wanted[QUEUE][72];
static int wanted_count, wanted_done;
static HANDLE wake;

static DWORD asked_at[QUEUE];
static void queue_donor(const char *donor) { /* lock held */
    int slot = wanted_count % QUEUE;
    /* A voice may be loaded later: ask again, but search memory at most every 30 seconds. */
    for (int i = 0; i < QUEUE; i++)
        if (!_stricmp(wanted[i], donor) && GetTickCount() - asked_at[i] < 30000) return;
    snprintf(wanted[slot], 72, "%s", donor);
    asked_at[slot] = GetTickCount();
    wanted_count++;
    if (wake) SetEvent(wake);
}

static void remember(const char *name, void *event) { /* lock held */
    int i = 0;
    while (i < count && _stricmp(seen[i].name, name)) i++;
    if (i == SEEN) return;
    if (i == count) { snprintf(seen[i].name, sizeof seen[i].name, "%s", name); count++; }
    seen[i].event = event;
}

/* Copies each writable region through ReadProcessMemory: the game may free it meanwhile. */
/* With whole_actor, name is a prefix such as "VO_obiwan_": every event of that actor is remembered at once, so
 * the first Combat or FallLand of a donor is swapped too and not only the ones heard before. */
static int found_total;
static void *find_event(const char *name, int whole_actor) {
    static unsigned char chunk[1 << 20];
    MEMORY_BASIC_INFORMATION info;
    unsigned char *at = (unsigned char *)0x10000;
    /* The buffer holds photographs of what was scanned: never answer with one of those copies. */
    const uint64_t buffer_low = (uint64_t)chunk, buffer_high = (uint64_t)chunk + sizeof chunk;
    void *first = NULL;
    size_t prefix = strlen(name);
    found_total = 0;
    if (!event_vtable) return NULL;
    while (VirtualQuery(at, &info, sizeof info)) {
        unsigned char *end = (unsigned char *)info.BaseAddress + info.RegionSize;
        if (info.State == MEM_COMMIT && info.Protect == PAGE_READWRITE) {
            for (unsigned char *p = info.BaseAddress; p < end; p += sizeof chunk) {
                SIZE_T n = (SIZE_T)(end - p) < sizeof chunk ? (SIZE_T)(end - p) : sizeof chunk, got;
                if (!ReadProcessMemory(GetCurrentProcess(), p, chunk, n, &got)) continue;
                for (SIZE_T i = 0; i + 8 <= got; i += 8) {
                    char found[72];
                    if (*(uint64_t *)(chunk + i) != event_vtable) continue;
                    if ((uint64_t)(p + i) >= buffer_low && (uint64_t)(p + i) < buffer_high) continue;
                    event_name(p + i, found, sizeof found);
                    if (whole_actor) {
                        if (_strnicmp(found, name, prefix)) continue;
                        EnterCriticalSection(&lock);
                        remember(found, p + i);
                        LeaveCriticalSection(&lock);
                        found_total++;
                        if (!first) first = p + i;
                    } else if (!_stricmp(found, name)) return p + i;
                }
            }
        }
        if (end <= at) break;
        at = end;
    }
    return first;
}

static void fetch(const char *donor) {
    void *event = find_event(donor, 0);
    EnterCriticalSection(&lock);
    if (event) remember(donor, event);
    say(event ? "donor ready" : "donor not loaded", donor);
    LeaveCriticalSection(&lock);
}

/* ---- preload: "load=<model>" brings the chosen voice's character, and its events, into memory ---- */
/* LoadResourcePath takes an MSVC std::string by value and destroys it (ScriptHookLSWSS.dll+0x3c1b0).
 * A path is over 15 chars, so its buffer comes from the hook's own operator new (+0x4841c). */
struct msvc_string { char *data; uint64_t unused, size, capacity; };
static void *(*create_handle)(void);
static void (*load_path)(void *, struct msvc_string *);
static void *(*hook_new)(size_t);
static void *(*player_entity)(void); /* also used by the owner check below */
static unsigned char (*is_loaded)(void *);
static void (*on_game_thread)(void (*)(void));

#define MODELS 64
static char models[MODELS][160];
static int model_count;
static void *load_handle; /* kept: releasing it could unload the voice again */
static char load_name[160];

static void load_now(void) {
    size_t n = strlen(load_name);
    load_handle = create_handle();
    if (!load_handle) return;
    struct msvc_string path = {hook_new(n + 1), 0, n, n};
    if (!path.data) { load_handle = NULL; return; }
    memcpy(path.data, load_name, n + 1);
    load_path(load_handle, &path);
}

static int rule_value(const char *key, char *value, size_t size) {
    FILE *f = fopen(rules_path, "r");
    char line[200];
    int found = 0;
    size_t n = strlen(key);
    if (!f) return 0;
    while (!found && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, key, n) && line[n] == '=' && line[n + 1])
            found = snprintf(value, size, "%s", line + n + 1) < (int)size;
    }
    fclose(f);
    return found;
}

static void preload(void) {
    char model[160], donor[40], event[72];
    if (!create_handle || !load_path || !hook_new || !is_loaded || !on_game_thread || !player_entity) return;
    size_t n = rule_value("load", model, sizeof model) ? strlen(model) : 0;
    if (n < 16 || n >= sizeof load_name || !player_entity()) return; /* only inside a level */
    for (int i = 0; i < model_count; i++)
        if (!strcmp(models[i], model)) return;
    if (model_count == MODELS) return;
    strcpy(models[model_count++], model);
    strcpy(load_name, model);
    load_handle = NULL;
    say("loading model", model);
    on_game_thread(load_now);
    for (int i = 0; i < 150 && !(load_handle && is_loaded(load_handle)); i++) Sleep(100);
    say(load_handle && is_loaded(load_handle) ? "model loaded" : "model did not finish", model);
    if (rule_value("player", donor, sizeof donor)) {
        snprintf(event, sizeof event, "VO_%s_", donor);
        void *found = find_event(event, 1);
        char total[24];
        snprintf(total, sizeof total, "%d events", found_total);
        EnterCriticalSection(&lock);
        say(found ? "voice is in memory" : "voice still not in memory", donor);
        say("donor events remembered", total);
        LeaveCriticalSection(&lock);
    }
}

static DWORD WINAPI loader(LPVOID unused) {
    for (;;) {
        char donor[72] = {0};
        WaitForSingleObject(wake, 1000);
        preload();
        for (;;) {
            EnterCriticalSection(&lock);
            int more = wanted_done < wanted_count;
            if (more) memcpy(donor, wanted[wanted_done++ % QUEUE], sizeof donor);
            LeaveCriticalSection(&lock);
            if (!more) break;
            fetch(donor);
        }
    }
    return 0;
}

/* ---- is the emitter part of the player? (entity layout used by the saber colors) ---- */
#define ENTITY_RVA 0x41e8b90
static uint64_t entity_vtable;
static void *(*player_entity)(void);

static uint64_t peek(uint64_t address) {
    uint64_t value = 0;
    SIZE_T got;
    ReadProcessMemory(GetCurrentProcess(), (void *)address, &value, sizeof value, &got);
    return value;
}

static int inside(uint64_t entity, uint64_t target, int depth, int *budget) {
    if (entity == target) return 1;
    if (depth > 14 || peek(entity) != entity_vtable) return 0;
    for (uint64_t c = peek(entity + 0x88); c && c != entity + 0x50 && --*budget > 0; c = peek(c + 0x30)) {
        if (c == target) return 1;
        if (peek(c) == entity_vtable && inside(c, target, depth + 1, budget)) return 1;
    }
    return 0;
}

/* Unbound Script Hook: rules apply to everyone, and the log says "not bound". */
static int from_player(void *emitter) {
    if (!player_entity) return 1;
    static uint64_t last_player;
    uint64_t now = (uint64_t)player_entity();
    if (now != last_player) { /* a switch is when crashes were seen: leave a trace */
        char text[32];
        snprintf(text, sizeof text, "%p", (void *)now);
        say("player entity is now", text);
        last_player = now;
    }
    if (!emitter) return 0;
    uint64_t player = (uint64_t)player_entity();
    int budget = 4096;
    int mine = player && inside(player, (uint64_t)emitter, 0, &budget);
    say("emitter", mine ? "is the player" : "is not in the player tree");
    return mine;
}

/* Returns the event to play; every event heard is learned, only the player's are swapped. Cached donors are re-checked: the game may have unloaded them. */
static void *choose(void *event, int mine) {
    char name[72], donor[72], check[72];
    event_name(event, name, sizeof name);
    EnterCriticalSection(&lock);
    /* Positive control: show the hook is reached even when nothing is a reaction. */
    if (++calls <= 150) say("call", name[0] ? name : "(unreadable name)");
    else if (!(calls % 500)) say("alive", name);
    if (_strnicmp(name, "VO_", 3)) {
        LeaveCriticalSection(&lock);
        return event;
    }
    int i = 0;
    while (i < count && _stricmp(seen[i].name, name)) i++;
    if (i < SEEN) {
        if (i == count) { strcpy(seen[i].name, name); count++; }
        seen[i].event = event;
    }
    void *result = event;
    say("play", name);
    if (mine && donor_name(name, donor, sizeof donor)) {
        for (i = 0; i < count && _stricmp(seen[i].name, donor); i++) {}
        if (i < count) event_name(seen[i].event, check, sizeof check);
        if (i < count && !_stricmp(check, donor)) {
            result = seen[i].event;
            say("swapped to", donor);
        } else {
            say("donor not available", donor);
            queue_donor(donor);
        }
    }
    LeaveCriticalSection(&lock);
    return result;
}

static void *detour(void *system, void *emitter, void *event, void *extra) {
    char name[72];
    event_name(event, name, sizeof name); /* effect rules follow the character, not the donor */
    int effect = _strnicmp(name, "VO_", 3) ? -1 : effect_for(name);
    int mine = !_strnicmp(name, "VO_", 3) && from_player(emitter);
    if (!mine) effect = -1;
    void *instance = original(system, emitter, choose(event, mine), extra);
    if (effect >= 0) apply_effect(instance, effect);
    return instance;
}

static void jump(unsigned char *at, const void *to) {
    static const unsigned char op[6] = {0xff,0x25,0,0,0,0}; /* jmp [rip] */
    memcpy(at, op, sizeof op);
    memcpy(at + sizeof op, &to, sizeof to);
}

/* Refuses, changing nothing, when the bytes are not the expected ones. */
static int install(unsigned char *target) {
    if (memcmp(target, prologue, STOLEN)) return 0;
    unsigned char *copy = VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    DWORD old;
    if (!copy) return 0;
    memcpy(copy, target, STOLEN);
    jump(copy + STOLEN, target + STOLEN);
    original = (play_fn)(void *)copy;
    if (!VirtualProtect(target, STOLEN, PAGE_EXECUTE_READWRITE, &old)) return 0;
    jump(target, (const void *)detour);
    VirtualProtect(target, STOLEN, old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, STOLEN);
    return 1;
}

#ifndef SWAP_TEST
/* The Script Hook may load after this plugin: wait for it, then serve donor requests. */
static DWORD WINAPI bind_and_load(LPVOID unused) {
    HMODULE hook = NULL;
    for (int i = 0; i < 600 && !(hook = GetModuleHandleA("ScriptHookLSWSS.dll")); i++) Sleep(100);
    IMAGE_NT_HEADERS *nt = hook ? (void *)((char *)hook + ((IMAGE_DOS_HEADER *)hook)->e_lfanew) : NULL;
    if (nt && nt->FileHeader.TimeDateStamp == 0x64dab915) {
        hook_new = (void *(*)(size_t))(void *)((char *)hook + 0x4841c);
        create_handle = (void *(*)(void))(void *)GetProcAddress(hook, "CreateResourceHandle");
        load_path = (void (*)(void *, struct msvc_string *))(void *)GetProcAddress(hook, "LoadResourcePath");
        is_loaded = (unsigned char (*)(void *))(void *)GetProcAddress(hook, "IsResourceLoaded");
        on_game_thread = (void (*)(void (*)(void)))(void *)GetProcAddress(hook, "GameMainThreadCallFunc");
        player_entity = (void *(*)(void))(void *)GetProcAddress(hook, "GetPlayerEntity");
    }
    say("script hook", hook && player_entity ? "bound" : "not bound");
    return loader(NULL);
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID unused) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);
    InitializeCriticalSection(&lock);
    out = fopen("scripts/voiceswap.log", "w");
    say("loaded", "");
    unsigned char *game = (unsigned char *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (void *)(game + ((IMAGE_DOS_HEADER *)game)->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != 0x641b2456) say("refused:", "other game build");
    else {
        make_string = (string_fn)(void *)(game + STRING_RVA);
        set_parameter = (set_fn)(void *)(game + SET_RVA);
        event_vtable = (uint64_t)game + EVENT_VTABLE_RVA;
        entity_vtable = (uint64_t)game + ENTITY_RVA;
        wake = CreateEventA(NULL, FALSE, FALSE, NULL);
        HANDLE thread = CreateThread(NULL, 0, bind_and_load, NULL, 0, NULL);
        if (thread) CloseHandle(thread);
        say(install(game + PLAY_RVA) ? "hook installed" : "refused: unexpected bytes", "");
    }
    return TRUE;
}
#endif
