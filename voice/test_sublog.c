/* Wine check: a function with the same prologue still runs as before, and its text is logged. */
#define SUBLOG_TEST
#include "sublog.c"
#include <assert.h>
/* Same first 16 bytes; then stores the text pointer at [rcx+0x70] when rax (=[rcx+0x68]) is set. */
__asm__(".intel_syntax noprefix\n.globl fake\nfake:\n"
        " .byte 0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x68,0x48,0x8b,0xd9,0x48,0x85,0xc0\n"
        " je 1f\n mov rax,[rdx+8]\n mov [rbx+0x70],rax\n"
        "1: add rsp,0x20\n pop rbx\n ret\n.att_syntax\n");
extern void fake(void *, struct subtitle *);
static uint64_t fake_player(void) { return 0x1234; }
int main(void) {
    out = stdout;
    void *object[16] = {0};
    object[13] = object; /* +0x68 non-null */
    struct subtitle event = {3, 0, "Darth Vader: line one\nline two"};
    assert(install((unsigned char *)(void *)fake));
    void (*volatile call)(void *, struct subtitle *) = fake;
    call(object, &event);
    assert(object[14] == (void *)event.text && lines == 1);
    assert(!install((unsigned char *)(void *)fake));
    FILE *rules = fopen("subname.test", "w");
    fputs("Luke=Nobody\nDarth Vader=Joao\n", rules);
    fclose(rules);
    rules_path = "subname.test";
    struct subtitle vader = {1, 0, "~7Darth Vader:~~ I find your lack of faith disturbing."};
    call(object, &vader);
    assert(!strcmp(object[14], "~7Joao:~~ I find your lack of faith disturbing."));
    struct subtitle luke = {1, 0, "~7Luke Skywalker:~~ I won't fail you."};
    call(object, &luke); /* "Luke" must not match "Luke Skywalker" */
    assert(object[14] == (void *)luke.text);
    /* A rule bound to a player entity applies only while that entity is the player. */
    current_player = fake_player;
    rules = fopen("subname.test", "w");
    fputs("Darth Vader=Joao|1234\n", rules);
    fclose(rules);
    call(object, &vader);
    assert(!strcmp(object[14], "~7Joao:~~ I find your lack of faith disturbing."));
    rules = fopen("subname.test", "w");
    fputs("Darth Vader=Joao|9999\n", rules);
    fclose(rules);
    call(object, &vader);
    assert(object[14] == (void *)vader.text);
    remove("subname.test");
    puts("sublog ok");
    return 0;
}
