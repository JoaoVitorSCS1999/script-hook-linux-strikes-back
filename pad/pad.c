/* LSWSSPad.dll: controller support for the CharacterCustomizer and JetPack mods.
 *
 * The mods read the keyboard with GetAsyncKeyState; their import of it is redirected here, so controller
 * buttons look like the keys set in their .ini files. The game's XInputGetState import is filtered so it
 * does not react while a mod menu is open. Nothing on disk is changed.
 *
 * Button icons are the game's own (glyphs.c). The controller family comes from Steam, or from
 * scripts/LSWSSPad.ini: [PROMPTS] Style=auto|xbox|ps4|ps5|switch.
 *
 *   View+Y  customizer menu       D-pad up/down  move      A  select
 *   View+X  jetpack menu          B              back      B  the creator's [F] prompt
 *   While the creator asks for a save name, A types a name ("PAD xx") and confirms.
 *   B (or the keyboard's back key) on the creator's first page leaves the creator.
 *
 * While a mod hides a character change (the hook's fade), it shows "Loading...".
 *
 * Hints are hidden while the game world is not running (pause menu, loading screens).
 *
 * Entering and leaving the creator, its character swap is hidden behind a full-screen curtain that follows
 * the hook's fade.
 *
 * It also draws a bar saying what each button or key does; like the game's prompts, it follows whatever was
 * used last: any key or the mouse, or any button, stick or trigger.
 */
#include <windows.h>
#include <xinput.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include "glyphs.h"

#define HOOK_STAMP 0x64dab915u
#define JET_STAMP 0x62996574u
#define CUSTOM_STAMP 0x629a93a9u
static void say(const char *what, unsigned value);
#define VOICE_LOG(what,value) say(what,value)
#include "folders.h"
static BYTE *module_at(const char *name, uint32_t stamp);
static void say(const char *what, unsigned value);
#include "creator.h"
#include "saber_runtime.h"
static uint32_t stamp_of(HMODULE m);
static void say_text(const char *label, const char *text);
#include "datapad.h"
#include "class_names.h"
#include "prefab_paths.h"

#define LATCH_MS 200   /* a press nobody reads in this time is dropped */
#define REPEAT_AFTER 400
#define REPEAT_EVERY 130
#define KB_REPEAT_AFTER 250 /* the keyboard repeats faster than the pad */
#define KB_REPEAT_EVERY 50

enum { MOD_CUSTOM, MOD_JET, MODS };

typedef DWORD(WINAPI *get_state_fn)(DWORD, XINPUT_STATE *);
static get_state_fn real_get_state;

static volatile BYTE virtual_down[256];
static volatile ULONGLONG latch[MODS][256];
static volatile LONG block_game;  /* 1 while a menu is open or until the buttons are let go */
static volatile ULONGLONG view_until;
static volatile LONG keyboard_last;
static volatile LONG exit_asked; /* the keyboard's "back" reached the customizer */
static int back_key = VK_NUMPAD0;
static volatile ULONGLONG enter_asked; /* when the customizer last saw the "enter the creator" key */

static void say(const char *what, unsigned value) {
    FILE *f = fopen("ScriptHookPad.log", "a");
    if (!f)
        return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(f, "%02d:%02d:%02d %s %#x\n", t.wHour, t.wMinute, t.wSecond, what, value);
    fclose(f);
}

static void press(int vk) {
    virtual_down[vk & 255] = 1;
    for (int m = 0; m < MODS; m++)
        latch[m][vk & 255] = GetTickCount64();
}
static void release(int vk) { virtual_down[vk & 255] = 0; }

/* The customizer's own character menu (F4, hub option 1) is a debugging tool now: the Datapad's "Created Characters" replaces it. It stays hidden unless
 * scripts/LSWSSPad.ini has [DEBUG] CharacterMenu=1. */
static int char_menu_debug, open_custom_vk = VK_F4;
static SHORT answer(int mod, int vk) {
    if (mod == MOD_CUSTOM && !char_menu_debug && (vk & 255) == (open_custom_vk & 255))
        return 0;
    SHORT s = GetAsyncKeyState(vk);
    if (mod == MOD_CUSTOM && vk == back_key && (s & 1))
        exit_asked = 1;
    vk &= 255;
    if (virtual_down[vk])
        s |= (SHORT)0x8000;
    if (latch[mod][vk] && GetTickCount64() - latch[mod][vk] < LATCH_MS)
        s |= 1;
    latch[mod][vk] = 0;
    if (mod == MOD_CUSTOM && vk == 'F' && (s & 1))
        enter_asked = GetTickCount64(); /* the mod only asks for it next to the hologram */
    return s;
}
static void setup_creator(void);
static SHORT WINAPI key_for_custom(int vk) {
    setup_creator();
    return answer(MOD_CUSTOM, vk);
}
static SHORT WINAPI key_for_jet(int vk) { return answer(MOD_JET, vk); }

static DWORD WINAPI state_for_game(DWORD user, XINPUT_STATE *state) {
    static DWORD packet[4];
    static XINPUT_GAMEPAD last[4];
    DWORD r = real_get_state(user, state);
    if (r != ERROR_SUCCESS || user > 3)
        return r;
    static ULONGLONG logged;
    if (block_game && (state->Gamepad.wButtons || abs(state->Gamepad.sThumbLX) > 12000 || abs(state->Gamepad.sThumbLY) > 12000) &&
        GetTickCount64() - logged > 1000) {
        logged = GetTickCount64();
        say("game polled pad while blocked, buttons", state->Gamepad.wButtons);
    }
    if (block_game) {
        memset(&state->Gamepad, 0, sizeof state->Gamepad);
    } else {
        /* View is held back so View+Y / View+X do not open the game's own screen; a tap is replayed. */
        if (state->Gamepad.wButtons & XINPUT_GAMEPAD_BACK)
            state->Gamepad.wButtons &= (WORD)~(XINPUT_GAMEPAD_BACK | XINPUT_GAMEPAD_X | XINPUT_GAMEPAD_Y | XINPUT_GAMEPAD_DPAD_UP);
        if (GetTickCount64() < view_until)
            state->Gamepad.wButtons |= XINPUT_GAMEPAD_BACK;
    }
    if (memcmp(&last[user], &state->Gamepad, sizeof last[user])) {
        last[user] = state->Gamepad;
        packet[user]++;
    }
    state->dwPacketNumber = packet[user];
    return r;
}

/* Replace one import of a loaded module; by name, or by ordinal when name is NULL. Returns the old pointer. */
static void *redirect(HMODULE module, const char *dll, const char *name, WORD ordinal, void *to) {
    BYTE *base = (BYTE *)module;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    DWORD rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + rva); rva && d->Name; d++) {
        if (_stricmp((char *)(base + d->Name), dll) || !d->OriginalFirstThunk)
            continue;
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + d->OriginalFirstThunk);
        IMAGE_THUNK_DATA *slots = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++) {
            int hit;
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))
                hit = !name && IMAGE_ORDINAL(names->u1.Ordinal) == ordinal;
            else
                hit = name && !strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData))->Name, name);
            if (!hit)
                continue;
            void *old = (void *)slots->u1.Function;
            DWORD protect;
            if (old == to || !VirtualProtect(&slots->u1.Function, 8, PAGE_READWRITE, &protect))
                return NULL;
            slots->u1.Function = (ULONGLONG)to;
            VirtualProtect(&slots->u1.Function, 8, protect, &protect);
            return old;
        }
    }
    return NULL;
}

static uint32_t stamp_of(HMODULE m) {
    BYTE *b = (BYTE *)m;
    return ((IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew))->FileHeader.TimeDateStamp;
}

static BYTE *module_at(const char *name, uint32_t stamp) {
    HMODULE m = GetModuleHandleA(name);
    return m && stamp_of(m) == stamp ? (BYTE *)m : NULL;
}
/* The open menu object of each mod, or NULL. */
static BYTE *creator_menu(void) {
    BYTE *c = module_at("CharacterCustomizer.dll", CUSTOM_STAMP);
    return c ? *(BYTE **)(c + 0x36340) : NULL;
}
static int (*custom_visible)(void);
static int menu_open(void) {
    if (custom_visible && custom_visible()) return 1;
    BYTE *c = module_at("CharacterCustomizer.dll", CUSTOM_STAMP);
    BYTE *j = module_at("LSWSSJetPackMod.dll", JET_STAMP);
    return creator_menu() || (c && *(void **)(c + 0x364c0)) || (j && *(void **)(j + 0xf9e0));
}
/* The creator's first page has no "back": B picks its last item, "Exit Customizer", instead. */
static int creator_at_first_page(void) {
    BYTE *m = creator_menu();
    return m && !*(void **)(m + 0x50);
}
static void tap(int vk) {
    press(vk);
    Sleep(90);
    release(vk);
    Sleep(90);
}
static void exit_creator(int down, int select) {
    BYTE *m = creator_menu();
    int n = (int)((*(BYTE **)(m + 0x38) - *(BYTE **)(m + 0x30)) / 0x28);
    if (n < 11)
        return;
    if (*(int *)(m + 0x28) != n - 1) { /* cursor just above the last item, then one "down" */
        *(int *)(m + 0x28) = n - 2;
        *(int *)(m + 0x48) = n - 11;
        *(int *)(m + 0x4c) = n - 1;
        tap(down);
    }
    if (creator_menu() == m && *(int *)(m + 0x28) == n - 1)
        tap(select);
}
static int typing_name(void) {
    HMODULE m = GetModuleHandleA("CharacterCustomizer.dll");
    return m && stamp_of(m) == CUSTOM_STAMP && *((volatile BYTE *)m + 0x35160);
}

static int game_focused(void) {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

/* ---- hint bar, drawn through the hook's own functions ---- */
struct text { char chars[16]; uint64_t size, capacity; }; /* MSVC std::string, short form: never freed */
typedef int (*add_rect_fn)(float, float, float, float, int, int, int, int, char);
typedef int (*add_text_fn)(struct text *, float, float, float, int, int, int, int, int, int, char);
typedef void (*remove_fn)(int);
static add_rect_fn add_rect;
static add_text_fn add_text;
static remove_fn remove_rect, remove_text;
static int rects[32], texts[16], rect_count, text_count;

/* Drawn like the game's own prompts: white key caps with dark letters, upper-case white labels, no panel.
 * All sizes are pixels on a 1920x1080 screen; the hook takes fractions of it. */
static void box(int x, int y, int w, int h, int shade) {
    if (rect_count < 32)
        rects[rect_count++] = add_rect(x / 1920.0f, y / 1080.0f, w / 1920.0f, h / 1080.0f,
                                       shade, shade, shade, 255, 0);
}
static void write(const char *what, int x, int y, float scale, int centred, int r, int g, int b) {
    struct text t = {0};
    size_t n = strlen(what) > 15 ? 15 : strlen(what);
    memcpy(t.chars, what, n);
    t.size = n;
    t.capacity = 15;
    if (text_count < 16)
        texts[text_count++] = add_text(&t, x / 1920.0f, y / 1080.0f, scale, 0, centred ? 2 : 0, r, g, b, 255, 0);
}
static void label(const char *what, int x, int y) {
    write(what, x + 2, y + 2, 1.2f, 0, 0, 10, 30); /* shadow, readable over any scene */
    write(what, x, y, 1.2f, 0, 255, 255, 255);
}

#define CAP 34 /* key cap height */

static int icons; /* the game's atlases can be drawn */
static int family = FAMILY_XBOX;

static void icon(int column, int row, int x, int y) { glyphs_add(column, row, x - 8, y - 8, CAP + 16); }

/* Which controller is in use, as Steam reports it. Asked without starting Steam Input, so the game's
 * own input is left alone; when Steam does not answer, the Xbox icons are used. */
static int detect_family(void) {
    char style[16];
    GetPrivateProfileStringA("PROMPTS", "Style", "auto", style, sizeof style, ".\\scripts\\LSWSSPad.ini");
    const char *names[] = {"xbox", "ps4", "ps5", "switch"};
    for (int i = 0; i < FAMILIES; i++)
        if (!_stricmp(style, names[i]))
            return i;
    HMODULE steam = GetModuleHandleA("steam_api64.dll");
    if (!steam)
        return FAMILY_XBOX;
    void *(*input)(void) = (void *(*)(void))(void *)GetProcAddress(steam, "SteamAPI_SteamInput_v001");
    uint64_t (*handle_of)(void *, int) =
        (uint64_t (*)(void *, int))(void *)GetProcAddress(steam, "SteamAPI_ISteamInput_GetControllerForGamepadIndex");
    int (*type_of)(void *, uint64_t) =
        (int (*)(void *, uint64_t))(void *)GetProcAddress(steam, "SteamAPI_ISteamInput_GetInputTypeForHandle");
    void *self = input && handle_of && type_of ? input() : NULL;
    uint64_t handle = self ? handle_of(self, 0) : 0;
    int type = handle ? type_of(self, handle) : 0;
    static int logged = -1;
    if (type != logged)
        say("steam controller type", logged = type);
    switch (type) { /* ESteamInputType */
    case 5: case 12: return FAMILY_PS4;    /* PS4, PS3 */
    case 13: return FAMILY_PS5;
    case 8: case 9: case 10: return FAMILY_SWITCH;
    default: return FAMILY_XBOX;
    }
}

/* A round button (controller) or a rounded key (keyboard), from horizontal strips. Returns its width. */
static int cap(const char *key, int x, int y, int round) {
    int w = round ? CAP : 20 + 12 * (int)strlen(key);
    if (w < CAP)
        w = CAP;
    if (round && icons) {
        switch (key[0]) {
        case 'X': icon(GLYPH_LEFT, x, y); break;
        case 'A': icon(GLYPH_BOTTOM, x, y); break;
        case 'B': icon(GLYPH_RIGHT, x, y); break;
        default: icon(GLYPH_TOP, x, y); break;
        }
        return w;
    }
    if (round) {
        static const int strip[][3] = {{11, 0, 3}, {6, 3, 4}, {3, 7, 4}, {1, 11, 4}, {0, 15, 4},
                                       {1, 19, 4}, {3, 23, 4}, {6, 27, 4}, {11, 31, 3}}; /* inset, top, height */
        for (int i = 0; i < 9; i++)
            box(x + strip[i][0], y + strip[i][1], w - 2 * strip[i][0], strip[i][2], 240);
    } else {
        box(x + 5, y, w - 10, 3, 240);
        box(x + 2, y + 3, w - 4, 3, 240);
        box(x, y + 6, w, CAP - 12, 240);
        box(x + 2, y + CAP - 6, w - 4, 3, 240);
        box(x + 5, y + CAP - 3, w - 10, 3, 240);
    }
    write(key, x + w / 2, y + 6, 1.15f, 1, 10, 20, 45);
    return w;
}
/* Keyboard keys: the game's own, from its keyboard atlas; drawn ones if it could not be read. */
static int key(int letter, const char *drawn, int x, int y) {
    if (!icons || !glyphs_have_keys())
        return cap(drawn, x, y, 0);
    glyphs_add_key(letter, x - 8, y - 8, CAP + 16);
    return CAP;
}
static int cross(int x, int y) {
    if (icons) {
        icon(GLYPH_DPAD_UD, x, y);
        return CAP;
    }
    box(x + 11, y + 1, 12, CAP - 2, 240);
    box(x + 1, y + 11, CAP - 2, 12, 240);
    return CAP;
}

enum { HINT_NONE, HINT_PAD_MENU, HINT_PAD_ROOT, HINT_KEY_MENU, HINT_KEY_ROOT, HINT_PAD_NAME, HINT_KEY_NAME,
       HINT_PAD_PROMPT, HINT_KEY_PROMPT, HINT_LOADING, HINT_HUB = 16 };

#define ROW 990      /* top of the caps */
#define LEFT 56      /* "back" side, as in the game */
#define PAST_MAP 300 /* the same, to the right of the minimap (the creator hides it) */
#define RIGHT 1864   /* "select" side ends here */

/* The customizer's panels have no title of their own: say which character and which saber are being
 * colored, in two short lines above the panel (the hook's text calls take 15 characters at most). */
static int title_ids[8], title_count;
static char title_shown[48];
static void title_line(const char *what,int y,float scale,int r,int g,int b) {
    struct text t={0};
    size_t n=strlen(what)>15?15:strlen(what);
    memcpy(t.chars,what,n);
    t.size=n;
    t.capacity=15;
    if (title_count<8 && add_text)
        title_ids[title_count++]=add_text(&t,0.275f,y/1080.0f,scale,0,2,r,g,b,255,0);
}
static void update_title(int hide) {
    const char *second=NULL;
    CCMenu *page=custom_base && !hide ? *current(0) : NULL;
    if (page && saber_title_name[0]) {
        if (page==&saber_page.menu) second="SABER COLOR 1";
        else if (page==&right_page.menu) second="SABER COLOR 2";
    }
    char key[48]={0};
    if (second) snprintf(key,sizeof key,"%s|%s",saber_title_name,second);
    if (!strcmp(key,title_shown) || !remove_text) return;
    while (title_count) remove_text(title_ids[--title_count]);
    snprintf(title_shown,sizeof title_shown,"%s",key);
    if (!second) return;
    title_line(saber_title_name,214,1.5f,0,10,30); /* shadow, readable over any scene */
    title_line(saber_title_name,212,1.5f,255,255,255);
    title_line(second,254,1.2f,0,10,30);
    title_line(second,252,1.2f,158,228,254);
    say("title shown",(unsigned)strlen(saber_title_name));
}

static void show_hint(int which) {
    static int shown = HINT_NONE;
    int left = creator_menu() ? LEFT : PAST_MAP;
    int state = which + 100 * (left == LEFT) + 1000 * family + 10000 * icons;
    if (state == shown || !add_rect || !add_text || !remove_rect || !remove_text)
        return;
    while (rect_count)
        remove_rect(rects[--rect_count]);
    while (text_count)
        remove_text(texts[--text_count]);
    shown = state;
    glyphs_clear();
    glyphs_publish(family);
    const int text_y = ROW + 6;
    int x = left;
    if (which >= HINT_HUB) {
        int mask = which - HINT_HUB;
        box(715, 374, 490, 332, 18);
        box(715, 374, 490, 5, 230);
        write("MODS", 960, 400, 1.6f, 1, 255, 216, 64);
        if (mask & 1) {
            label("1 / Y", 750, 478);
            label("CHARACTERS", 895, 478);
        }
        if (mask & 2) {
            label("2 / X", 750, 542);
            label("JETPACK", 895, 542);
        }
        label("F2 / B", 750, 620);
        label("CLOSE", 895, 620);
        return;
    }
    switch (which) {
    case HINT_PAD_MENU:
    case HINT_PAD_ROOT:
        x += cap("B", x, ROW, 1) + 10;
        label(which == HINT_PAD_ROOT ? "EXIT" : "BACK", x, text_y);
        x += 110;
        x += cross(x, ROW) + 10;
        label("MOVE", x, text_y);
        label("SELECT", RIGHT - CAP - 108, text_y);
        cap("A", RIGHT - CAP, ROW, 1);
        break;
    case HINT_KEY_MENU:
    case HINT_KEY_ROOT:
        x += cap("A", x, ROW, 0) + 10;
        label(which == HINT_KEY_ROOT ? "EXIT" : "BACK", x, text_y);
        x += 110;
        x += cap("W", x, ROW, 0) + 10;
        x += cap("S", x, ROW, 0) + 10;
        label("MOVE", x, text_y);
        label("SELECT", RIGHT - 80 - 108, text_y);
        cap("D", RIGHT - 80, ROW, 0);
        break;
    case HINT_PAD_NAME:
        x += cap("B", x, ROW, 1) + 10;
        label("ERASE", x, text_y);
        label("SAVE AS PAD", RIGHT - CAP - 190, text_y);
        cap("A", RIGHT - CAP, ROW, 1);
        break;
    case HINT_KEY_NAME:
        if (icons && glyphs_have_keys()) {
            glyphs_add_backspace(x - 8, ROW - 8, CAP + 16);
            glyphs_add_enter(RIGHT - CAP - 8, ROW - 8, CAP + 16);
            x += (CAP + 16) * 3 / 2;
        } else {
            x += cap("BKSP", x, ROW, 0) + 10;
            cap("ENTER", RIGHT - 80, ROW, 0);
        }
        label("ERASE", x, text_y);
        label("SAVE", RIGHT - 80 - 80, text_y);
        break;
    case HINT_PAD_PROMPT:
        x += cap("B", x, ROW, 1) + 10;
        label("CUSTOMIZER", x, text_y);
        break;
    case HINT_KEY_PROMPT:
        x += key(LETTER_F, "F", x, ROW) + 10;
        label("CUSTOMIZER", x, text_y);
        break;
    case HINT_LOADING:
        label("LOADING...", RIGHT - 160, text_y);
        break;
    }
    glyphs_publish(family);
}

/* The mod's "PRESS [F] TO ENTER..." (made invisible by patch_customizer.py) is in the hook's list while the
 * player is in range. */
static int creator_prompt_shown(void) {
    BYTE *h = module_at("ScriptHookLSWSS.dll", HOOK_STAMP);
    if (!h)
        return 0;
    BYTE *a = *(BYTE **)(h + 0x5d180), *end = *(BYTE **)(h + 0x5d188);
    for (; a < end; a += 0x150) {
        uint64_t size = *(uint64_t *)(a + 16), capacity = *(uint64_t *)(a + 24);
        if (size >= 9 && capacity >= 16 && !strncmp(*(char **)a, "PRESS [F]", 9)) {
            return 1;
        }
    }
    return 0;
}

/* The hook's fade state: -1 when no transition is running. */
static int fading(void) {
    BYTE *h = module_at("ScriptHookLSWSS.dll", HOOK_STAMP);
    return h && *(volatile int *)(h + 0x5c04c) != -1;
}

/* The hook detours a game routine that runs while the world does, and jumps on through a pointer it
 * keeps. Putting a counter in that pointer tells whether the world is running, without patching code. */
__attribute__((used)) volatile uint64_t world_ticks;
__attribute__((used)) void *world_next;
static void view_update(void);
/* Called on the game's thread at every world tick, with the hooked routine's own registers saved. */
__attribute__((used)) void view_tick(void) { view_update(); }
__attribute__((naked)) static void world_tick(void) {
    __asm__(
        "lock incq world_ticks(%rip)\n\t"
        "push %rax\n\tpush %rcx\n\tpush %rdx\n\tpush %r8\n\tpush %r9\n\tpush %r10\n\tpush %r11\n\t"
        "sub $128, %rsp\n\t"
        "movdqu %xmm0, 32(%rsp)\n\tmovdqu %xmm1, 48(%rsp)\n\tmovdqu %xmm2, 64(%rsp)\n\t"
        "movdqu %xmm3, 80(%rsp)\n\tmovdqu %xmm4, 96(%rsp)\n\tmovdqu %xmm5, 112(%rsp)\n\t"
        "call view_tick\n\t"
        "movdqu 32(%rsp), %xmm0\n\tmovdqu 48(%rsp), %xmm1\n\tmovdqu 64(%rsp), %xmm2\n\t"
        "movdqu 80(%rsp), %xmm3\n\tmovdqu 96(%rsp), %xmm4\n\tmovdqu 112(%rsp), %xmm5\n\t"
        "add $128, %rsp\n\t"
        "pop %r11\n\tpop %r10\n\tpop %r9\n\tpop %r8\n\tpop %rdx\n\tpop %rcx\n\tpop %rax\n\t"
        "jmpq *world_next(%rip)");
}
static int world_paused(void) {
    static uint64_t seen;
    static ULONGLONG moved;
    static int was;
    BYTE *h = module_at("ScriptHookLSWSS.dll", HOOK_STAMP);
    if (!h)
        return 0;
    void *volatile *slot = (void *volatile *)(h + 0x5d068);
    if (*slot && *slot != (void *)world_tick) {
        world_next = *slot;
        InterlockedExchangePointer(slot, (void *)world_tick);
        say("world tick counter installed", 1);
    }
    ULONGLONG now = GetTickCount64();
    if (world_ticks != seen) {
        seen = world_ticks;
        moved = now;
    }
    int paused = world_ticks && now - moved > 250;
    if (paused != was)
        say("world paused", was = paused);
    return paused;
}

/* The creator swaps the player's character on the way in and out. Cover those two transitions, not the
 * ones of the character loader. Returns the curtain's opacity. */
static int creator_curtain(void) {
    static int covering, was_fading;
    BYTE *h = module_at("ScriptHookLSWSS.dll", HOOK_STAMP);
    BYTE *c = module_at("CharacterCustomizer.dll", CUSTOM_STAMP);
    int now_fading = fading();
    if (now_fading && !was_fading && c)
        covering = *(volatile int *)(c + 0x35f60) == 3 /* leaving */ || GetTickCount64() - enter_asked < 2000;
    was_fading = now_fading;
    if (!now_fading)
        covering = 0;
    if (!covering || !h)
        return 0;
    int level = *(volatile int *)(h + 0x5d050);
    return level < 0 ? 0 : level > 255 ? 255 : level;
}

static void load_drawing(void) {
    HMODULE hook = GetModuleHandleA("ScriptHookLSWSS.dll");
    if (add_rect || !hook || stamp_of(hook) != HOOK_STAMP)
        return;
    add_text = (add_text_fn)(void *)GetProcAddress(hook, "AddDrawText");
    remove_rect = (remove_fn)(void *)GetProcAddress(hook, "RemoveDrawRect");
    remove_text = (remove_fn)(void *)GetProcAddress(hook, "RemoveDrawText");
    add_rect = (add_rect_fn)(void *)GetProcAddress(hook, "AddDrawRect");
}

/* The native menu owns removal of the rectangle returned by this callback. */
static int menu_rect(float x,float y,float w,float h,int r,int g,int b,int a,char flag) {
    if (x==0.725f && y==0.04f && w==0.11f && r==233 && g==255 && b==255 &&
        custom_base && custom_base==module_at("CharacterCustomizer.dll",CUSTOM_STAMP)) {
        CCMenu *active=*current(1);
        for (Page *p=roots[1]; p; p=p->child) {
            if (&p->menu==active && p->width>211) {
                w=p->width/1920.0f;
                x=0.78f-w/2;
                break;
            }
        }
    }
    return add_rect(x,y,w,h,r,g,b,a,flag);
}

/* Initialize on the customizer's own input thread before opening a menu. */
static void setup_creator(void) {
    BYTE *base=module_at("CharacterCustomizer.dll",CUSTOM_STAMP);
    if (!base) return;
    static ULONGLONG retry;
    if (base[0x1d0d0]==0x48 && base[0x1d0d1]==0x83) {
        retry=0;
        if (install_folders(base)) say("customizer folders",1);
    }
    if (GetTickCount64()>=retry) {
        retry=GetTickCount64()+1000;
        if (add_ventress(base)) say("Ventress class",1);
        if (!*current(0) && !*current(1)) {
            int renamed=rename_classes(base);
            if (renamed) say("classes renamed",(unsigned)renamed);
        }
        if (base==custom_base && (on_character_loaded || bind_sabers()) && install_sabers()) retry=UINT64_MAX;
    }
    if (base!=custom_base) return;
#ifndef NO_VOICE_ROW
    if (add_voice_row(*current(0))) say("Voice menu",1);
#endif
    if (*(volatile int *)(base+0x35f60)!=2) editor_color=shared_color(0);
    if (*(volatile int *)(base+0x35f60)!=2) editor_voice=(Voice){0,0};
    if (!*current(0)) save_dir[0]=0;
    if (add_rect && *(add_rect_fn *)(base+0x363a8)==add_rect)
        InterlockedCompareExchangePointer((void *volatile *)(base+0x363a8),
                                          (void *)menu_rect,(void *)add_rect);

}

/* Real key presses seen while the creator asks for a name (the hook sees only real input: press() is virtual). */
static volatile LONG name_keys;
/* A pad has no keyboard: A types a default name and confirms it. If the player already typed a name with the keyboard,
 * A only confirms it (before, "PAD XX" was appended to the typed name). */
static void type_save_name(void) {
    if (name_keys) {
        if (typing_name()) { press(VK_RETURN); Sleep(90); release(VK_RETURN); }
        return;
    }
    unsigned n = (unsigned)(GetTickCount64() / 1000);
    int keys[] = {'P', 'A', 'D', VK_SPACE, 'A' + (int)(n / 26 % 26), 'A' + (int)(n % 26), VK_RETURN};
    for (unsigned i = 0; i < sizeof keys / sizeof *keys && typing_name(); i++) {
        press(keys[i]);
        Sleep(90);
        release(keys[i]);
        Sleep(60);
    }
}

struct binding { WORD button; int vk; int repeats; };

static volatile LONG hub, hub_key, wheel_notches, mouse_dx;

/* Any key or mouse use. Low-level hooks only watch: unlike GetAsyncKeyState they take nothing from the mods. */
static LRESULT CALLBACK on_keyboard(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN) && game_focused()) {
        keyboard_last = 1;
        DWORD vk = ((KBDLLHOOKSTRUCT *)lp)->vkCode;
        if (!(((KBDLLHOOKSTRUCT *)lp)->flags & LLKHF_INJECTED) && typing_name())
            InterlockedExchange(&name_keys, 1);
        if (hub && (vk == '1' || vk == '2')) {
            InterlockedExchange(&hub_key, vk);
            return 1;
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);
}
static LRESULT CALLBACK on_mouse(int code, WPARAM wp, LPARAM lp) {
    static POINT last;
    if (code == HC_ACTION && game_focused()) {
        POINT at = ((MSLLHOOKSTRUCT *)lp)->pt;
        if (wp != WM_MOUSEMOVE || abs(at.x - last.x) + abs(at.y - last.y) > 8) /* not sensor noise */
            keyboard_last = 1;
        if (wp == WM_MOUSEMOVE && abs(at.x - last.x) < 300)
            InterlockedExchangeAdd(&mouse_dx, at.x - last.x);
        last = at;
        if (wp == WM_MOUSEWHEEL)
            InterlockedExchangeAdd(&wheel_notches, (SHORT)HIWORD(((MSLLHOOKSTRUCT *)lp)->mouseData) / 120);
    }
    return CallNextHookEx(NULL, code, wp, lp);
}
static DWORD WINAPI watch_keyboard(LPVOID unused) {
    MSG message;
    HMODULE exe = GetModuleHandleA(NULL);
    if (!SetWindowsHookExA(WH_KEYBOARD_LL, on_keyboard, exe, 0) || !SetWindowsHookExA(WH_MOUSE_LL, on_mouse, exe, 0))
        say("keyboard or mouse watch failed", GetLastError());
    while (GetMessageA(&message, NULL, 0, 0) > 0)
        DispatchMessageA(&message);
    return 0;
}

static int pad_in_use(const XINPUT_GAMEPAD *g) {
    return g->wButtons || g->bLeftTrigger > 60 || g->bRightTrigger > 60 || abs(g->sThumbLX) > 12000 ||
           abs(g->sThumbLY) > 12000 || abs(g->sThumbRX) > 12000 || abs(g->sThumbRY) > 12000;
}

/* The native F handler tests the press edge and then queries key-down again.
 * Keep F down through its next 10 ms poll, including short physical taps. */
static int station_press(WORD pressed,int at_station,int wait_release) {
    return at_station && !wait_release && (pressed & XINPUT_GAMEPAD_B);
}

/* Character turn and camera zoom while the customizer is open.
 * Turn: right stick left/right, Q/E. Zoom: right stick up/down, mouse wheel, - and +.
 * The turn goes through the game's own SetRotation (transform+0x70 degrees); the zoom slides the camera
 * entity along the line to the player. */
#define VIEW_TURN_DPS 140.0f
#define VIEW_ZOOM_PER_S 0.9f
#define VIEW_MOUSE_MDEG 250 /* millidegrees per pixel while a mouse button is held */
#define VIEW_ZOOM_MIN 0.35f
#define VIEW_ZOOM_MAX 3.0f
typedef void (*set_vec_fn)(void *, float *);
static float view_zoom = 1.0f, view_written[3];
static int view_has_written;
static volatile float view_in_turn, view_in_zoom;
#ifdef VIEW_PROFILE
/* Diagnostic: where does the time go while the creator menu is open? Summary in the log every 2 s. */
static volatile LONG prof_calls, prof_plugin, prof_writes, prof_over;
static unsigned prof_max_total, prof_max_pos, prof_max_rot;
static volatile int view_on_plugin_thread;
static unsigned prof_us(LARGE_INTEGER a) {
    LARGE_INTEGER b, f; QueryPerformanceCounter(&b); QueryPerformanceFrequency(&f);
    return (unsigned)((b.QuadPart - a.QuadPart) * 1000000 / f.QuadPart);
}
static unsigned prof_max_player, prof_max_camera, prof_max_probe;
static void prof_max(unsigned *max, LARGE_INTEGER since) { unsigned us = prof_us(since); if (us > *max) *max = us; }
static void prof_note(unsigned *max, LARGE_INTEGER since) { prof_max(max, since); InterlockedIncrement(&prof_writes); }
#else
#define prof_note(max, since) ((void)0)
#define prof_max(max, since) ((void)0)
#define prof_max_player dummy_player
#define prof_max_camera dummy_camera
static unsigned dummy_player __attribute__((unused)), dummy_camera __attribute__((unused));
#define prof_max_rot dummy_rot
#define prof_max_pos dummy_pos
static unsigned dummy_rot __attribute__((unused)), dummy_pos __attribute__((unused));
#endif
static void *camera_transform(BYTE *h) {
    void *(*camera)(void) = (void *(*)(void))GetProcAddress((HMODULE)h, "GetPlayerCamera");
    LARGE_INTEGER tc; QueryPerformanceCounter(&tc);
    BYTE *c = camera ? (BYTE *)camera() : NULL;
    prof_max(&prof_max_camera, tc);
    if (!c || IsBadReadPtr(c + 0x88, 8)) return NULL;
    BYTE *t = *(BYTE **)(c + 0x88);
    return t && !IsBadReadPtr(t, 0xb0) ? t : NULL;
}
static volatile LONG view_in_active, view_in_delta; /* delta: millidegrees dragged with the mouse */
/* Runs on the game's own world tick (or, if that is not running, from the plugin thread). */
static BYTE *cam_t, *cam_for; /* camera transform kept while the creator menu stays open */
static void view_update_inner(void) {
#ifdef NO_VIEW
    return; /* diagnostic build: rotate and zoom off */
#endif
    static LARGE_INTEGER at, freq;
    LARGE_INTEGER tick;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&tick);
    float dt = at.QuadPart ? (float)(tick.QuadPart - at.QuadPart) / (float)freq.QuadPart : 0.0f;
    at = tick;
    if (dt > 0.1f) dt = 0.1f;
    float turn = view_in_turn, zoom_step = view_in_zoom;
    int active = view_in_active;
    /* The next opening asks again, but only once nothing is left to put back: after losing focus the zoom still
     * has to return to 1.0 and that needs the camera, which must not be asked for again (half a second each). */
    if (!active && !view_has_written) { cam_t = NULL; return; }
    BYTE *h = module_at("ScriptHookLSWSS.dll", HOOK_STAMP);
    void *(*player)(void) = h ? (void *(*)(void))GetProcAddress((HMODULE)h, "GetPlayerEntity") : NULL;
    LARGE_INTEGER tp; QueryPerformanceCounter(&tp);
    BYTE *p = player ? (BYTE *)player() : NULL;
    prof_max(&prof_max_player, tp);
    if (!p || IsBadReadPtr(p + 0x88, 8)) return;
    BYTE *pt = *(BYTE **)(p + 0x88);
    if (!pt || IsBadReadPtr(pt, 0xb0)) return;
    /* The creator swaps the player entity on the way in: wait until it has stayed put. */
    static BYTE *last_player;
    static ULONGLONG player_since;
    ULONGLONG clock = GetTickCount64();
    if (p != last_player) { last_player = p; player_since = clock; view_has_written = 0; }
    if (clock - player_since < 800) return;
    set_vec_fn set_rotation = (set_vec_fn)(void *)*(void **)(h + 0x5cff8);
    set_vec_fn set_position = (set_vec_fn)(void *)*(void **)(h + 0x5d000);
    /* Mouse movement arrives in bursts; spread what is pending over the next frames. */
    static float pending;
    pending += (float)InterlockedExchange(&view_in_delta, 0) / 1000.0f;
    if (!active) pending = 0.0f;
    float drag = pending * (1.0f - expf(-22.0f * dt));
    if (fabsf(pending) < 0.02f) drag = pending;
    pending -= drag;
    if (active && (turn != 0.0f || drag != 0.0f) && set_rotation) {
        float *q = (float *)(pt + 0x90);
        float yaw = 2.0f * atan2f(q[1], q[3]) * 57.29578f + turn * VIEW_TURN_DPS * dt + drag;
        float e[4] = {0.0f, yaw, 0.0f, 0.0f};
        LARGE_INTEGER t0; QueryPerformanceCounter(&t0);
        set_rotation(pt, e);
        prof_note(&prof_max_rot, t0);
    }
    /* GetPlayerCamera takes about half a second per call (measured), so ask once per menu opening and per
     * player, not on every update: the update runs every few milliseconds. */
    if (cam_for != p || !cam_t || IsBadReadPtr(cam_t, 0xb0)) {
        cam_t = (BYTE *)camera_transform(h);
        cam_for = p;
    }
    BYTE *ct = cam_t;
    if (!ct || !set_position) return;
    float *cam = (float *)(ct + 0xa0), *pos = (float *)(pt + 0xa0);
    static float target = 1.0f;
    if (active) {
        target -= zoom_step * VIEW_ZOOM_PER_S * dt * target;
        if (target < VIEW_ZOOM_MIN) target = VIEW_ZOOM_MIN;
        if (target > VIEW_ZOOM_MAX) target = VIEW_ZOOM_MAX;
    } else
        target = 1.0f;
    float next = view_zoom + (target - view_zoom) * (1.0f - expf(-14.0f * dt)); /* ease toward the target */
    if (fabsf(next - target) < 0.0005f) next = target;
    if (next < VIEW_ZOOM_MIN) next = VIEW_ZOOM_MIN;
    if (next > VIEW_ZOOM_MAX) next = VIEW_ZOOM_MAX;
    if (!active && !view_has_written) { view_zoom = 1.0f; return; }
    /* If the camera still holds what we wrote, the game did not move it: only rescale. */
    int held = view_has_written && fabsf(cam[0] - view_written[0]) < 1e-4f && fabsf(cam[1] - view_written[1]) < 1e-4f &&
               fabsf(cam[2] - view_written[2]) < 1e-4f;
    float ratio = held ? next / view_zoom : next;
    if (!held && view_has_written == 2) say("camera moved by the game", 0);
    if (held && ratio == 1.0f) { view_zoom = next; return; }
    float out[4] = {pos[0] + (cam[0] - pos[0]) * ratio, pos[1] + (cam[1] - pos[1]) * ratio,
                    pos[2] + (cam[2] - pos[2]) * ratio, 0.0f};
    LARGE_INTEGER t1; QueryPerformanceCounter(&t1);
    set_position(ct, out);
    prof_note(&prof_max_pos, t1);
    memcpy(view_written, out, sizeof view_written);
    view_has_written = next == 1.0f && !active ? 0 : 2;
    view_zoom = next;
}

#ifdef VIEW_PROFILE
static void view_update(void) {
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    view_update_inner();
    unsigned us = prof_us(t);
    InterlockedIncrement(&prof_calls);
    if (view_on_plugin_thread) InterlockedIncrement(&prof_plugin);
    if (us > prof_max_total) prof_max_total = us;
    if (us > 1000) InterlockedIncrement(&prof_over);
    static ULONGLONG next;
    ULONGLONG now = GetTickCount64();
    if (view_in_active && now >= next) {
        if (next) {
            say("view calls", (unsigned)prof_calls); say("view calls from plugin thread", (unsigned)prof_plugin);
            say("view game writes", (unsigned)prof_writes); say("view calls over 1ms", (unsigned)prof_over);
            say("view max us total", prof_max_total); say("view max us SetPosition", prof_max_pos); say("view max us SetRotation", prof_max_rot);
            say("view max us GetPlayerEntity", prof_max_player); say("view max us GetPlayerCamera", prof_max_camera);
        }
        next = now + 2000;
        prof_calls = prof_plugin = prof_writes = prof_over = 0; prof_max_total = prof_max_pos = prof_max_rot = prof_max_player = prof_max_camera = 0;
    }
}
#else
static void view_update(void) { view_update_inner(); }
#endif

/* Leaving the creator without having touched anything must give the player back the character they had.
 * Entering swaps the player into "Character Customizer Player" (a plain civilian, all white) through the
 * game's change-identity system; the exit only closes the menu. So: remember the prefab of the character
 * while the creator is idle, note whether anything was selected, and on a clean exit ask for that prefab. */
#define CREATOR_NAME "Character Customizer Player"
static char orig_name[96];
static uintptr_t orig_player;
static int creator_session, creator_selected, orig_was_custom, restoring;
static int select_vk = VK_NUMPAD5;
static ULONGLONG orig_captured_at;
static uintptr_t white_player; /* the creator's own player entity, seen while the menu is open */

static void say_text(const char *label, const char *text) {
    char line[360];
    snprintf(line, sizeof line, "%s: %.280s", label, text && *text ? text : "(empty)");
    say(line, 0);
}

static int entity_name(uintptr_t e, char *out, size_t size) {
    out[0] = 0;
    if (!e || IsBadReadPtr((void *)(e + 0x60), 8)) return 0;
    const char *t = *(const char **)(e + 0x60);
    if (!t || (uintptr_t)t < 0x10000 || IsBadReadPtr(t, 2)) return 0;
    size_t n = 0;
    while (n + 1 < size && !IsBadReadPtr(t + n, 1) && t[n]) { out[n] = t[n]; n++; }
    out[n] = 0;
    return n > 0;
}

static const char *prefab_for(const char *entity) {
    char lower[96];
    size_t n = 0;
    for (; entity[n] && n < sizeof lower - 1; n++) lower[n] = (char)tolower((unsigned char)entity[n]);
    lower[n] = 0;
    for (size_t i = 0; i < sizeof prefab_paths / sizeof *prefab_paths; i++)
        if (!strcmp(prefab_paths[i].name, lower)) return prefab_paths[i].path;
    return NULL;
}

static int restore_file; /* 1: load the character file again, 0: change identity to the prefab */
static DWORD WINAPI restore_thread(LPVOID arg) {
    const char *path = (const char *)arg;
    if (restore_file) {
        char who[96];
        uintptr_t now = player ? (uintptr_t)player() : 0;
        if (now && entity_name(now, who, sizeof who) && !strcmp(who, CREATOR_NAME)) {
            say_text("restoring the loaded character", last_rel);
            load_character(last_rel, last_path, 1, NULL);
            say("loaded character restored", 1);
        } else say("restore skipped: player is not the creator one", 0);
        restoring = 0;
        return 0;
    }
    HMODULE hook = (HMODULE)module_at("ScriptHookLSWSS.dll", HOOK_STAMP);
    void *(*get_world)(void *) = hook ? (void *(*)(void *))(void *)GetProcAddress(hook, "GetWorld") : NULL;
    void *(*get_system)(void *) = hook ? (void *(*)(void *))(void *)GetProcAddress(hook, "GetChangeIdentitySystemFromWorld") : NULL;
    void (*request)(void *, void *, const char *) = hook ? (void (*)(void *, void *, const char *))(void *)GetProcAddress(hook, "RequestChangeIdentityTo") : NULL;
    uintptr_t now = player ? (uintptr_t)player() : 0;
    char name[96];
    if (get_world && get_system && request && now && entity_name(now, name, sizeof name) && !strcmp(name, CREATOR_NAME)) {
        void *world = get_world((void *)now), *system = world ? get_system(world) : NULL;
        if (system && now == (uintptr_t)player()) {
            say("restoring the original character", 1);
            request(system, (void *)now, path);
            for (int i = 0; i < 1500 && (uintptr_t)player() == now; i++) Sleep(10);
            say((uintptr_t)player() != now ? "original character restored" : "original character timed out", 1);
            custom_loaded_at = 0; /* the restored player is a game character, not a loaded file */
            datapad_forget();
        } else say("restore skipped: no change-identity system", 0);
    } else say("restore skipped: player is not the creator one", 0);
    restoring = 0;
    return 0;
}

/* Called every poll. pressed: buttons that went down now (the keyboard's D, Enter and Space count as A). */
/* Puts the remembered created character back (datapad.h, [DATAPAD] RestoreLast). Ready means: a player entity that is not the creator's, has
 * stayed the same while the world kept running (120 world ticks, counted from the hook's own tick, not a timer), no fade, no pause, no load in
 * progress. Once per entity: the entity a load produces is skipped, so a load cannot trigger another. */
extern volatile uint64_t world_ticks;
static void lastchar_tick(int focused, int paused, int loading) {
    static int enabled = -1;
    static uintptr_t seen, handled;
    static uint64_t seen_at;
    if (enabled < 0) {
        enabled = GetPrivateProfileIntA("DATAPAD", "RestoreLast", 1, DATAPAD_INI) == 1;
        say("datapad: restore last character", (unsigned)enabled);
    }
    if (!enabled || !player || !custom_base || restoring || creator_session || datapad_busy || datapad_thread_live ||
        !focused || paused || loading) return;
    uintptr_t now = (uintptr_t)player();
    if (!now) { seen = 0; return; }
    if (now != seen) { seen = now; seen_at = world_ticks; return; }
    if (now == handled || now == datapad_done_player || now == custom_loaded_player || world_ticks - seen_at < 120) return;
    char name[96], rel[MAX_PATH], path[MAX_PATH];
    if (!entity_name(now, name, sizeof name) || !strcmp(name, CREATOR_NAME)) return;
    handled = now;
    if (!datapad_recall(rel, sizeof rel)) return;
    DWORD attr = INVALID_FILE_ATTRIBUTES;
    if (datapad_safe_rel(rel) && snprintf(path, sizeof path, ROOT "%s.dat", rel) < (int)sizeof path) attr = GetFileAttributesA(path);
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
        say_text("datapad: remembered file is gone", rel);
        datapad_forget();
        return;
    }
    if (InterlockedExchange(&datapad_busy, 1)) return;
    char *copy = _strdup(rel);
    HANDLE t = copy ? CreateThread(NULL, 0, datapad_thread, copy, 0, NULL) : NULL;
    if (!t) { free(copy); InterlockedExchange(&datapad_busy, 0); return; }
    CloseHandle(t);
    say_text("datapad: restoring the last created character", rel);
}

static void creator_restore_tick(WORD pressed, int focused) {
    BYTE *c = module_at("CharacterCustomizer.dll", CUSTOM_STAMP);
    if (!c || !player || restoring) return;
    /* 0 not in the hub or no player, 1 waiting in the hub for the enter button, 2 inside, 3 leaving
     * (read from the customizer's own state machine). The swap into the white character happens on 1 -> 2. */
    int state = *(volatile int *)(c + 0x35f60);
    int inside = state >= 2;
    uintptr_t now = (uintptr_t)player();
    char name[96];
    if (!inside && !creator_session) {
        static int told;
        if (!told && now) { told = 1; entity_name(now, name, sizeof name); say_text("first idle player", name); }
        /* Idle: keep track of who the player is. A character loaded from a file is not restored. */
        /* Not while the swap into the white character is under way (it keeps its prefab name for a moment),
         * and never the white entity itself. */
        int swapping = enter_asked && GetTickCount64() - enter_asked < 15000;
        if (now && !swapping && now != white_player && now != orig_player &&
            entity_name(now, name, sizeof name) && strcmp(name, CREATOR_NAME)) {
            strcpy(orig_name, name);
            say_text("player while idle", name);
            orig_player = now;
            orig_captured_at = GetTickCount64(); /* whether it came from a file is decided when the creator closes */
        }
        return;
    }
    if (inside) {
        if (state == 2 && now) white_player = now;
        if (!creator_session) { creator_session = 1; creator_selected = 0; say("creator session", 1); }
        static int select_before;
        int select_now = focused && (GetAsyncKeyState(select_vk) & 0x8000);
        BYTE *menu = creator_menu();
        if (menu && ((pressed & XINPUT_GAMEPAD_A) || (select_now && !select_before))) {
            CCMenu *m = (CCMenu *)menu;
            if (m->rows && m->index >= 0 && m->index < m->end - m->rows &&
                m->rows[m->index].select != (void (*)(void))(c + 0x1d110)) {
                if (!creator_selected) say("creator selection made", 1);
                creator_selected = 1;
            }
        }
        select_before = select_now;
        /* A character loaded from a file or a player that changed under the menu is a choice too. */
        if (state == 2 && custom_loaded_player && now == custom_loaded_player) creator_selected = 1;
        return;
    }
    /* back to 0 or 1: the session is over. */
    creator_session = 0;
    int ours = entity_name(now, name, sizeof name) && !strcmp(name, CREATOR_NAME);
    const char *path = orig_name[0] ? prefab_for(orig_name) : NULL;
    say("creator closed, selected", creator_selected);
    say_text("remembered original", orig_name);
    say_text("its prefab", path);
    /* A character loaded from a file keeps the class prefab's name, so the name cannot tell it apart, and the
     * load reports itself a few seconds after the player appears. It is the one whose load finished within 20 s
     * of the moment the player was noted (or the very same entity). */
    {
        ULONGLONG near_gap = orig_captured_at > custom_loaded_at ? orig_captured_at - custom_loaded_at : custom_loaded_at - orig_captured_at;
        orig_was_custom = last_rel[0] && custom_loaded_at && (orig_player == custom_loaded_player || near_gap < 20000);
        say_text(orig_was_custom ? "that player came from a file" : "that player is a game character", orig_name);
    }
    int again = orig_was_custom && last_rel[0];
    if (!creator_selected && ours && (again || (!orig_was_custom && path))) {
        restoring = 1;
        restore_file = again;
        HANDLE t = CreateThread(NULL, 0, restore_thread, (LPVOID)path, 0, NULL);
        if (t) CloseHandle(t); else restoring = 0;
    } else if (!creator_selected && ours)
        say(orig_was_custom ? "no restore: the loaded file is unknown" : "no restore: prefab unknown", 0);
    orig_player = 0; /* the white player is not an original to remember */
}

#include "customizer_guard.h"

static DWORD WINAPI poll(LPVOID unused) {
    ULONGLONG station_until=0;
    const char *cc = ".\\scripts\\CharacterCustomizer.ini", *jp = ".\\scripts\\LSWSSJetPackMod.ini";
    int open_custom = GetPrivateProfileIntA("KEYS", "OPEN_CHARACTER_MENU_KEY", VK_F4, cc);
    open_custom_vk = open_custom;
    char_menu_debug = GetPrivateProfileIntA("DEBUG", "CharacterMenu", 0, ".\\scripts\\LSWSSPad.ini") == 1;
    say("character menu (debug ini)", (unsigned)char_menu_debug);
    int open_jet = GetPrivateProfileIntA("KEYS", "OPEN_MENU_KEY", VK_F3, jp);
    struct binding menu[] = {
        {XINPUT_GAMEPAD_DPAD_UP, GetPrivateProfileIntA("KEYS", "MENU_KEY_UP", VK_NUMPAD8, cc), 1},
        {XINPUT_GAMEPAD_DPAD_DOWN, GetPrivateProfileIntA("KEYS", "MENU_KEY_DOWN", VK_NUMPAD2, cc), 1},
        {XINPUT_GAMEPAD_A, GetPrivateProfileIntA("KEYS", "MENU_KEY_SELECT", VK_NUMPAD5, cc), 0},
        {XINPUT_GAMEPAD_B, GetPrivateProfileIntA("KEYS", "MENU_KEY_BACK", VK_NUMPAD0, cc), 0},
    };
    back_key = menu[3].vk;
    HMODULE last_custom = NULL, last_jet = NULL;
    ULONGLONG recheck = 0;
    int f2_before = 0;
    WORD before = 0;
    int held[256] = {0}, combo = 0, wait_release = 0, was_open = 0;
    ULONGLONG since[4] = {0}, repeated[4] = {0};

    for (;; Sleep(8)) {
        HMODULE custom = GetModuleHandleA("CharacterCustomizer.dll"), jet = GetModuleHandleA("LSWSSJetPackMod.dll");
        /* Check new modules immediately. A same-address reload needs a periodic check. */
        cguard_guard_name();   /* as soon as the customizer has bound its pointers, before the first level swap */
        ULONGLONG now = GetTickCount64();
        poll_sabers(now);
        if (custom != last_custom || jet != last_jet || now >= recheck) {
            custom_visible = custom ? (int (*)(void))(void *)GetProcAddress(custom, "CCMenuVisible") : NULL;
            if (custom && redirect(custom, "USER32.dll", "GetAsyncKeyState", 0, key_for_custom))
                say("customizer keys redirected", 1);
            if (jet && redirect(jet, "USER32.dll", "GetAsyncKeyState", 0, key_for_jet))
                say("jetpack keys redirected", 1);
            last_custom = custom;
            last_jet = jet;
            recheck = now + 250;
        }

        XINPUT_STATE s;
        WORD buttons = 0;
        float stick_x = 0.0f, stick_y = 0.0f;
        for (DWORD user = 0; user < 4; user++)
            if (real_get_state(user, &s) == ERROR_SUCCESS) {
                buttons |= s.Gamepad.wButtons;
                if (abs(s.Gamepad.sThumbRX) > 9000) stick_x = s.Gamepad.sThumbRX / 32768.0f;
                if (abs(s.Gamepad.sThumbRY) > 9000) stick_y = s.Gamepad.sThumbRY / 32768.0f;
                if (pad_in_use(&s.Gamepad) && game_focused())
                    keyboard_last = 0;
            }
        int focused = game_focused();
        if (!focused)
            buttons = 0;
        /* The keyboard moves through the menu like the pad: W/S (or the arrows) move, D, Enter or Space
         * select, A or Backspace go back. The numpad keys keep working through the customizer itself. */
        WORD pad_buttons = buttons;
        if (focused && menu_open() && !typing_name()) {
            if ((GetAsyncKeyState('W') | GetAsyncKeyState(VK_UP)) & 0x8000) buttons |= XINPUT_GAMEPAD_DPAD_UP;
            if ((GetAsyncKeyState('S') | GetAsyncKeyState(VK_DOWN)) & 0x8000) buttons |= XINPUT_GAMEPAD_DPAD_DOWN;
            if ((GetAsyncKeyState('D') | GetAsyncKeyState(VK_RETURN) | GetAsyncKeyState(VK_SPACE)) & 0x8000)
                buttons |= XINPUT_GAMEPAD_A;
            if ((GetAsyncKeyState('A') | GetAsyncKeyState(VK_BACK)) & 0x8000) buttons |= XINPUT_GAMEPAD_B;
        }
        WORD pressed = buttons & (WORD)~before;
        select_vk = menu[2].vk;
        creator_restore_tick(pressed, focused);
        int open = menu_open(), typing = typing_name();
        if (!typing)
            InterlockedExchange(&name_keys, 0);
        if (pressed) {
            say("pad pressed", pressed);
        }

        int want[256] = {0};
        int paused = world_paused(), loading = fading();
        lastchar_tick(focused, paused, loading);
        int at_station = focused && !open && !typing && !paused && !loading && creator_prompt_shown();
        int f2 = focused && (GetAsyncKeyState(VK_F2) & 0x8000);
        int toggle = (f2 && !f2_before) ||
                     ((buttons & XINPUT_GAMEPAD_BACK) && (pressed & XINPUT_GAMEPAD_DPAD_UP));
        f2_before = f2;
        LONG choice = InterlockedExchange(&hub_key, 0);
        int available = (custom && char_menu_debug ? 1 : 0) | (jet ? 2 : 0);
        if (!focused || paused || open || typing || !available || loading)
            hub = 0;
        else if (toggle)
            hub = !hub;
        if (hub || toggle) {
            if (buttons & XINPUT_GAMEPAD_BACK) combo = 1;
            if (pressed & XINPUT_GAMEPAD_B) hub = 0;
            if (hub && !toggle) {
                if (custom && char_menu_debug && (choice == '1' || (pressed & XINPUT_GAMEPAD_Y))) {
                    want[open_custom & 255] = 1;
                    hub = 0;
                } else if (jet && (choice == '2' || (pressed & XINPUT_GAMEPAD_X))) {
                    want[open_jet & 255] = 1;
                    hub = 0;
                }
            }
            wait_release = 1;
        } else if (buttons & XINPUT_GAMEPAD_BACK) {
            if (buttons & XINPUT_GAMEPAD_Y) want[open_custom & 255] = 1, combo = 1;
            if (buttons & XINPUT_GAMEPAD_X) want[open_jet & 255] = 1, combo = 1;
        } else {
            if ((before & XINPUT_GAMEPAD_BACK) && !combo && !open)
                view_until = now + 120; /* a plain tap of View goes on to the game */
            combo = 0;
            if (typing) {
                if (pressed & XINPUT_GAMEPAD_A) type_save_name();
                if (buttons & XINPUT_GAMEPAD_B) want[VK_BACK] = 1;
            } else if (open && !wait_release) {
                if ((pressed & XINPUT_GAMEPAD_B) && creator_at_first_page()) {
                    exit_creator(menu[1].vk, menu[2].vk);
                    wait_release = 1;
                } else
                for (int i = 0; i < 4; i++) {
                    if (!(buttons & menu[i].button))
                        continue;
                    want[menu[i].vk & 255] = 1;
                    if (pressed & menu[i].button)
                        since[i] = repeated[i] = now;
                    else if (menu[i].repeats && !(pad_buttons & menu[i].button) &&
                             now - since[i] > KB_REPEAT_AFTER && now - repeated[i] > KB_REPEAT_EVERY) {
                        repeated[i] = now;
                        press(menu[i].vk);
                    } else if (menu[i].repeats && now - since[i] > REPEAT_AFTER && now - repeated[i] > REPEAT_EVERY) {
                        repeated[i] = now;
                        press(menu[i].vk);
                    }
                }
            } else if (station_press(pressed,at_station,wait_release)) {
                station_until=now+120;
                wait_release = 1;
            }
        }
        if (!focused || paused || loading || open || typing || hub) station_until=0;
        if (now<station_until) want['F']=1;
        /* The same key from the keyboard leaves the creator too. */
        if (InterlockedExchange(&exit_asked, 0) && creator_at_first_page() && !typing)
            exit_creator(menu[1].vk, menu[2].vk);
        for (int vk = 1; vk < 256; vk++) {
            if (want[vk] && !held[vk]) press(vk);
            if (!want[vk] && held[vk]) release(vk);
            held[vk] = want[vk];
        }
        if (combo || (was_open && !open))
            wait_release = 1;
        if (!buttons)
            wait_release = 0;
        /* Entering the creator loads for several seconds before its menu exists; the character must not
         * react to the pad meanwhile. Held from the "enter" request until the menu shows (15 s at most). */
        static ULONGLONG last_open;
        if (open)
            last_open = now;
        ULONGLONG asked_enter = enter_asked;
        int entering = asked_enter && asked_enter > last_open && now - asked_enter < 15000;
        block_game = hub || open || typing || wait_release || loading || entering;
        {
            /* The game must not read W A S D, Space or Q E while the menu is open (not while a name is typed). */
            static int kb_blocked;
            int want_block = focused && open && !typing;
            if (want_block != kb_blocked) {
                BYTE *hook = module_at("ScriptHookLSWSS.dll", HOOK_STAMP);
                void (*block_keys)(char) = hook ? (void (*)(char))(void *)GetProcAddress((HMODULE)hook, "BlockKeyboardInput") : NULL;
                if (block_keys) {
                    block_keys((char)want_block);
                    kb_blocked = want_block;
                    say("game keyboard blocked", (unsigned)want_block);
                }
            }
        }
        {
            static int shown = -1;
            int code = (hub ? 1 : 0) | (open ? 2 : 0) | (typing ? 4 : 0) | (wait_release ? 8 : 0) |
                       (custom_visible && custom_visible() ? 16 : 0) | (creator_menu() ? 32 : 0) | (loading ? 64 : 0) | (entering ? 128 : 0);
            if (code != shown) {
                shown = code;
                say("block state hub1 open2 typing4 wait8 visible16 creator32 loading64 entering128", code);
            }
        }

        load_drawing();
        icons = glyphs_ready(module_at("ScriptHookLSWSS.dll", HOOK_STAMP), say);
        static ULONGLONG asked;
        if (now - asked > 1000) {
            asked = now;
            family = detect_family();
        }
        int hint = HINT_NONE;
        if (typing)
            hint = keyboard_last ? HINT_KEY_NAME : HINT_PAD_NAME;
        else if (open)
            hint = creator_at_first_page() ? (keyboard_last ? HINT_KEY_ROOT : HINT_PAD_ROOT)
                   : (keyboard_last ? HINT_KEY_MENU : HINT_PAD_MENU);
        else if (at_station)
            hint = keyboard_last ? HINT_KEY_PROMPT : HINT_PAD_PROMPT;
        if (hub) hint = HINT_HUB + available;
        if (paused && !creator_menu())
            hint = HINT_NONE;
        int dark = icons ? creator_curtain() : 0;
        glyphs_curtain(dark);
        show_hint(dark ? HINT_NONE : loading ? HINT_LOADING : hint);
        update_title(dark);
        {
            static ULONGLONG opened_at;
            if (!open) opened_at = 0; else if (!opened_at) opened_at = now;
            int view = focused && open && !typing && !hub && creator_menu() && now - opened_at > 800;
            float turn = stick_x, zoom = stick_y;
            if (view) {
                if (GetAsyncKeyState('E') & 0x8000) turn += 1.0f;
                if (GetAsyncKeyState('Q') & 0x8000) turn -= 1.0f;
                if (GetAsyncKeyState(VK_OEM_PLUS) & 0x8000) zoom += 1.0f;
                if (GetAsyncKeyState(VK_OEM_MINUS) & 0x8000) zoom -= 1.0f;
                zoom += (float)InterlockedExchange(&wheel_notches, 0) * 0.12f / (VIEW_ZOOM_PER_S * 0.016f);
            } else
                InterlockedExchange(&wheel_notches, 0);
            if (view && ((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON)) & 0x8000))
                InterlockedExchangeAdd(&view_in_delta, InterlockedExchange(&mouse_dx, 0) * VIEW_MOUSE_MDEG);
            else
                InterlockedExchange(&mouse_dx, 0);
            view_in_turn = turn;
            view_in_zoom = zoom;
            view_in_active = view;
            /* With the world ticking, the tick applies it in step with the frames. */
            static uint64_t ticks_seen;
            static ULONGLONG ticks_at;
            if (world_ticks != ticks_seen) { ticks_seen = world_ticks; ticks_at = now; }
            if ((view || view_has_written) && now - ticks_at > 100) {
#ifdef VIEW_PROFILE
                view_on_plugin_thread = 1;
#endif
                view_update();
#ifdef VIEW_PROFILE
                view_on_plugin_thread = 0;
#endif
            }
        }
        was_open = open;
        before = buttons;
    }
    return 0;
}


/* The game turns each pad into one common record (vtable slot 0 of XInputDevicePC, PS4PadInputDevicePC and
 * SwitchProControllerInputDevicePC): +0x10..+0x2f sticks and triggers, +0x30 buttons. Filtering that record
 * covers every pad type, not only XInput. Each slot is checked against its known function before patching. */
typedef void (*poll_fn)(void *, ULONG_PTR, ULONG_PTR, ULONG_PTR);
static struct device_filter { DWORD vtable, poll; poll_fn real; const char *name; } device_filters[] = {
    {0x4325e68, 0x3447c50, NULL, "XInput"},
    {0x4325ea8, 0x344c7a0, NULL, "PS4"},
    {0x4326e10, 0x344d830, NULL, "SwitchPro"},
};
static void neutral_pad(struct device_filter *f, void *self, ULONG_PTR a, ULONG_PTR b, ULONG_PTR c) {
    f->real(self, a, b, c);
    if (block_game)
        memset((BYTE *)self + 0x10, 0, 0x24); /* +0x10..+0x33: axes, triggers, buttons */
}
#define DEVICE_WRAPPER(n) static void device_poll_##n(void *s, ULONG_PTR a, ULONG_PTR b, ULONG_PTR c) { neutral_pad(&device_filters[n], s, a, b, c); }
DEVICE_WRAPPER(0) DEVICE_WRAPPER(1) DEVICE_WRAPPER(2)
static void (*const device_wrappers[])(void *, ULONG_PTR, ULONG_PTR, ULONG_PTR) = {device_poll_0, device_poll_1, device_poll_2};

static int install_device_filters(HMODULE exe) {
    int n = 0;
    for (int i = 0; i < 3; i++) {
        struct device_filter *f = &device_filters[i];
        void **slot = (void **)((BYTE *)exe + f->vtable);
        if ((BYTE *)*slot != (BYTE *)exe + f->poll) {
            say("pad device slot differs", f->vtable);
            continue;
        }
        DWORD old;
        if (!VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old))
            continue;
        f->real = (poll_fn)*slot;
        *slot = (void *)device_wrappers[i];
        VirtualProtect(slot, sizeof *slot, old, &old);
        n++;
    }
    return n;
}

static DWORD WINAPI start(LPVOID unused) {
    HMODULE exe = GetModuleHandleA(NULL);
    /* XInputGetState is ordinal 2 of XINPUT1_3, imported by number. */
    HMODULE xinput = LoadLibraryA("XINPUT1_3.dll");
    real_get_state = xinput ? (get_state_fn)GetProcAddress(xinput, (LPCSTR)2) : NULL;
    if (!real_get_state) {
        say("no XInput", 0);
        return 0;
    }
    void *old = redirect(exe, "XINPUT1_3.dll", NULL, 2, state_for_game);
    if (old)
        real_get_state = (get_state_fn)old;
    say("game controller filter installed", old != NULL);
    say("pad device filters installed", (unsigned)install_device_filters(exe));
    say("datapad slot", (unsigned)install_datapad(exe));
    CloseHandle(CreateThread(NULL, 0, watch_keyboard, NULL, 0, NULL));
    return poll(NULL);
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
    HMODULE pin;
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(self);
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCSTR)DllMain, &pin);
    DeleteFileA("ScriptHookPad.log");
    CloseHandle(CreateThread(NULL, 0, start, NULL, 0, NULL));
    return TRUE;
}
