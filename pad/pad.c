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
#include "glyphs.h"

#define HOOK_STAMP 0x64dab915u
#define JET_STAMP 0x62996574u
#define CUSTOM_STAMP 0x629a93a9u
#include "folders.h"
static BYTE *module_at(const char *name, uint32_t stamp);
static void say(const char *what, unsigned value);
#include "creator.h"
#include "saber_runtime.h"

#define LATCH_MS 200   /* a press nobody reads in this time is dropped */
#define REPEAT_AFTER 400
#define REPEAT_EVERY 130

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

static SHORT answer(int mod, int vk) {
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
        x += key(LETTER_NUM0, "NUM 0", x, ROW) + 10;
        label(which == HINT_KEY_ROOT ? "EXIT" : "BACK", x, text_y);
        x += 110;
        x += key(LETTER_NUM8, "NUM 8", x, ROW) + 10;
        x += key(LETTER_NUM2, "NUM 2", x, ROW) + 10;
        label("MOVE", x, text_y);
        label("SELECT", RIGHT - 80 - 108, text_y);
        key(LETTER_NUM5, "NUM 5", RIGHT - 80, ROW);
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
__attribute__((naked)) static void world_tick(void) {
    __asm__("lock incq world_ticks(%rip)\n\tjmpq *world_next(%rip)");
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
        if (base==custom_base && (on_character_loaded || bind_sabers()) && install_sabers()) retry=UINT64_MAX;
    }
    if (base!=custom_base) return;
    if (*(volatile int *)(base+0x35f60)!=2) editor_color=0;
    if (!*current(0)) save_dir[0]=0;
    if (add_rect && *(add_rect_fn *)(base+0x363a8)==add_rect)
        InterlockedCompareExchangePointer((void *volatile *)(base+0x363a8),
                                          (void *)menu_rect,(void *)add_rect);
}

static void type_save_name(void) {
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

static volatile LONG hub, hub_key;

/* Any key or mouse use. Low-level hooks only watch: unlike GetAsyncKeyState they take nothing from the mods. */
static LRESULT CALLBACK on_keyboard(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN) && game_focused()) {
        keyboard_last = 1;
        DWORD vk = ((KBDLLHOOKSTRUCT *)lp)->vkCode;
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
        last = at;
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
static DWORD WINAPI poll(LPVOID unused) {
    ULONGLONG station_until=0;
    const char *cc = ".\\scripts\\CharacterCustomizer.ini", *jp = ".\\scripts\\LSWSSJetPackMod.ini";
    int open_custom = GetPrivateProfileIntA("KEYS", "OPEN_CHARACTER_MENU_KEY", VK_F4, cc);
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
        for (DWORD user = 0; user < 4; user++)
            if (real_get_state(user, &s) == ERROR_SUCCESS) {
                buttons |= s.Gamepad.wButtons;
                if (pad_in_use(&s.Gamepad) && game_focused())
                    keyboard_last = 0;
            }
        int focused = game_focused();
        if (!focused)
            buttons = 0;
        WORD pressed = buttons & (WORD)~before;
        int open = menu_open(), typing = typing_name();
        if (pressed) {
            say("pad pressed", pressed);
        }

        int want[256] = {0};
        int paused = world_paused(), loading = fading();
        int at_station = focused && !open && !typing && !paused && !loading && creator_prompt_shown();
        int f2 = focused && (GetAsyncKeyState(VK_F2) & 0x8000);
        int toggle = (f2 && !f2_before) ||
                     ((buttons & XINPUT_GAMEPAD_BACK) && (pressed & XINPUT_GAMEPAD_DPAD_UP));
        f2_before = f2;
        LONG choice = InterlockedExchange(&hub_key, 0);
        int available = (custom ? 1 : 0) | (jet ? 2 : 0);
        if (!focused || paused || open || typing || !available || loading)
            hub = 0;
        else if (toggle)
            hub = !hub;
        if (hub || toggle) {
            if (buttons & XINPUT_GAMEPAD_BACK) combo = 1;
            if (pressed & XINPUT_GAMEPAD_B) hub = 0;
            if (hub && !toggle) {
                if (custom && (choice == '1' || (pressed & XINPUT_GAMEPAD_Y))) {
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
                    else if (menu[i].repeats && now - since[i] > REPEAT_AFTER && now - repeated[i] > REPEAT_EVERY) {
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
        block_game = hub || open || typing || wait_release;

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
        was_open = open;
        before = buttons;
    }
    return 0;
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
