/* Helpers for plugins that call ScriptHookLSWSS exports. Header only, MinGW or MSVC.
   - shl_str: the MSVC std::string layout the string exports expect. The export EMPTIES the string
     (do not reuse it) and the hook frees heap strings with the MSVC allocator, so only short strings
     (15 characters or less, stored inside the object) are safe from another compiler.
   - shl_wait_api: waits until the hook finished parsing the game's API (APIParserDone), with a hang guard.
   - Unresolved API: since patch_hook.py every unresolved API slot is a stub
     that returns 0 and is written to ScriptHookLSWSS.log as "unres slot xxx" (look there when a feature is dead).
   - GameMainThreadCallFunc (patched): FIFO, thread-safe, ALL calls queued when the frame starts run in that
     frame; a call that queues itself again runs once per frame. At most 256 waiting; extra calls are dropped. */
#ifndef SHL_API_H
#define SHL_API_H
#include <windows.h>
#include <string.h>

typedef struct { char buf[16]; size_t size, cap; } shl_str;   /* MSVC std::string, small-string form */

static int shl_str_set(shl_str *s, const char *text) {      /* 0 if the text does not fit inside the object */
    size_t n = strlen(text);
    memset(s, 0, sizeof *s);
    if (n > 15) return 0;
    memcpy(s->buf, text, n); s->size = n; s->cap = 15;
    return 1;
}

static int shl_wait_api(DWORD timeout_ms) {                 /* returns 1 when the parser is done, 0 on timeout */
    HMODULE h = GetModuleHandleA("ScriptHookLSWSS.dll");
    unsigned char (*done)(void) = h ? (unsigned char (*)(void))(void *)GetProcAddress(h, "APIParserDone") : NULL;
    DWORD t0 = GetTickCount();
    while (done && !done()) { if (GetTickCount() - t0 > timeout_ms) return 0; Sleep(50); }
    return done != NULL;
}
#endif
