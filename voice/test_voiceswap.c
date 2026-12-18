/* Wine check: a function with the same prologue receives the donor event only when a rule matches. */
#define SWAP_TEST
#include "voiceswap.c"
#include <assert.h>
/* Same first 14 bytes, then returns its third argument. */
__asm__(".intel_syntax noprefix\n.globl fake\nfake:\n"
        " .byte 0x48,0x8b,0xc4,0x56,0x57,0x41,0x56,0x48,0x81,0xec,0xa0,0x00,0x00,0x00\n"
        " mov rax,r8\n add rsp,0xa0\n pop r14\n pop rdi\n pop rsi\n ret\n.att_syntax\n");
extern void *fake(void *, void *, void *, void *);
struct event { char pad[0xa0]; const char *name; };
static char applied[2][32];
static void *fake_string(void *slot, const char *text) { *(const char **)slot = text; return slot; }
static uint64_t fake_set(void *handle, void *name, void *value) {
    strcpy(applied[0], *(const char **)name);
    strcpy(applied[1], *(const char **)value);
    return 1;
}
/* Stand-ins for the hook: check the string layout and release it like the real destructor. */
static int loads;
static char loaded_path[160];
static void *fake_handle(void) { static int handle; return &handle; }
static void fake_load(void *handle, struct msvc_string *path) {
    assert(path->capacity >= 16 && path->size == strlen(path->data) && path->size <= path->capacity);
    strcpy(loaded_path, path->data);
    free(path->data);
    loads++;
}
static unsigned char fake_loaded(void *handle) { return 1; }
static void fake_dispatch(void (*work)(void)) { work(); }
static void *fake_player_root;
static void *fake_player(void) { return fake_player_root; }
int main(void) {
    InitializeCriticalSection(&lock);
    out = stdout;
    assert(install((unsigned char *)(void *)fake));
    void *(*volatile play)(void *, void *, void *, void *) = fake;
    struct event vader = {{0}, "audio/metadata/serialized/vo_darthvader_jump.audio_event"};
    struct event trooper = {{0}, "VO_GenMale1_Jump"}, other = {{0}, "DX_Line"};
    FILE *f = fopen("swap.test", "w");
    fputs("DarthVader=GenMale1\n", f);
    fclose(f);
    rules_path = "swap.test";
    assert(play(0, 0, &vader, 0) == &vader);   /* donor not heard yet */
    assert(play(0, 0, &trooper, 0) == &trooper);
    assert(play(0, 0, &vader, 0) == &trooper);
    assert(play(0, 0, &other, 0) == &other && play(0, 0, 0, 0) == 0);
    trooper.name = "Reused_Memory";             /* unloaded donor must not be used */
    assert(play(0, 0, &vader, 0) == &vader);
    f = fopen("swap.test", "w");
    fputs("effect.DarthVader=stormtrooper\n", f);
    fclose(f);
    make_string = fake_string;
    set_parameter = fake_set;
    assert(play(0, 0, &other, 0) == &other && !applied[0][0]);
    assert(play(0, 0, &vader, 0) == &vader);
    assert(!strcmp(applied[0], "DX_Helmet") && !strcmp(applied[1], "Stormtrooper"));
    remove("swap.test");
    assert(!install((unsigned char *)(void *)fake));
    /* a donor nobody played is found in memory by vtable and name */
    static uint64_t fake_vtable[2];
    struct event *hidden = VirtualAlloc(NULL, sizeof *hidden, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    event_vtable = (uint64_t)fake_vtable;
    memcpy(hidden->pad, &event_vtable, 8);
    hidden->name = "VO_ObiWan_Jump";
    assert(find_event("vo_obiwan_jump", 0) == hidden && !find_event("VO_Nobody_Jump", 0));
    fetch("VO_ObiWan_Jump");
    assert(!_stricmp(seen[count - 1].name, "VO_ObiWan_Jump") && seen[count - 1].event == hidden);
    /* "load=" finds every event of the donor at once, so the first Combat of a donor is swapped too */
    struct event *hidden2 = VirtualAlloc(NULL, sizeof *hidden2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    memcpy(hidden2->pad, &event_vtable, 8);
    hidden2->name = "VO_ObiWan_Combat";
    int before = count;
    assert(find_event("VO_obiwan_", 1) != NULL && found_total == 2 && count == before + 1);
    assert(!_stricmp(seen[count - 1].name, "VO_ObiWan_Combat") && seen[count - 1].event == hidden2);
    assert(find_event("VO_Nobody_", 1) == NULL && found_total == 0);
    /* entity tree membership */
    static uint64_t vt, root[32], child[32], leaf[16];
    entity_vtable = (uint64_t)&vt;
    root[0] = child[0] = entity_vtable;
    root[0x88 / 8] = (uint64_t)child;
    child[0x30 / 8] = (uint64_t)root + 0x50;
    child[0x88 / 8] = (uint64_t)leaf;
    leaf[0x30 / 8] = (uint64_t)child + 0x50;
    int budget = 100;
    assert(inside((uint64_t)root, (uint64_t)leaf, 0, &budget));
    budget = 100;
    assert(!inside((uint64_t)root, 0x1234, 0, &budget));
    /* rules apply to the player's sounds only; others are still learned */
    f = fopen("swap.test", "w");
    fputs("DarthVader=GenMale1\neffect.DarthVader=Stormtrooper\n", f);
    fclose(f);
    trooper.name = "VO_GenMale1_Jump";
    assert(play(0, 0, &trooper, 0) == &trooper);
    player_entity = fake_player;
    fake_player_root = root;
    applied[0][0] = 0;
    assert(play(0, (void *)leaf, &vader, 0) == &trooper && applied[0][0]);
    applied[0][0] = 0;
    assert(play(0, (void *)0x1234, &vader, 0) == &vader && !applied[0][0]);
    /* "player" rules stick to the first actor heard after they are written */
    Sleep(50);
    f = fopen("swap.test", "w");
    fputs("player=GenMale1\n", f);
    fclose(f);
    {   /* a celebration from another actor must not decide whose voice this is */
        Sleep(50);
        f = fopen("swap.test", "w");
        fputs("player=GenMale1\n", f);
        fclose(f);
        struct event win = {{0}, "VO_GenFemRough1_Win"};
        assert(play(0, (void *)leaf, &win, 0) == &win);
    }
    assert(play(0, (void *)leaf, &vader, 0) == &trooper);
    /* a shared line from an unknown actor does not identify it and stays as it is */
    struct event stranger = {{0}, "VO_Stranger_Win"};
    assert(play(0, (void *)leaf, &stranger, 0) == &stranger);
    /* one character can use several actors (jump from one, combat cry from another): each is swapped */
    struct event donor_combat = {{0}, "VO_GenMale1_Combat"};
    assert(play(0, (void *)0x1234, &donor_combat, 0) == &donor_combat); /* another emitter: only learned */
    struct event luke_combat = {{0}, "VO_LukeSkywalker_Combat"};
    assert(play(0, (void *)leaf, &luke_combat, 0) == &donor_combat);
    struct event luke_jump = {{0}, "VO_LukeSkywalker_Jump"};
    assert(play(0, (void *)leaf, &luke_jump, 0) == &trooper);
    assert(play(0, (void *)0x1234, &luke_jump, 0) == &luke_jump); /* not the player's emitter */
    remove("swap.test");
    create_handle = fake_handle;
    load_path = fake_load;
    hook_new = malloc;
    is_loaded = fake_loaded;
    on_game_thread = fake_dispatch;
    f = fopen("swap.test", "w");
    fputs("player=obiwan\nload=chars/minifig/obiwan/obiwan_padawan.prefab_baked\n", f);
    fclose(f);
    preload();
    preload(); /* the same model is requested once */
    assert(loads == 1 && !strcmp(loaded_path, "chars/minifig/obiwan/obiwan_padawan.prefab_baked"));
    remove("swap.test");
    puts("swap ok");
    return 0;
}
