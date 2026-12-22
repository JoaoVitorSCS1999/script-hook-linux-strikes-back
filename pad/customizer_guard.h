/* Guards CharacterCustomizer.dll's own per-tick reads through the hook (taken from the stations WIP, stations.h). Reported crash 2026-12-22 entering the
 * Venator: ScriptHook+0x3c493 called from CharacterCustomizer+0x17e53 (GetWorldName on a stale world during the level swap). */
typedef void *(*StationNameFn)(void *out, void *world);
static StationNameFn cguard_real_name;
static void *cguard_safe_name(void *out, void *world) {
    if (cguard_real_name && world && !IsBadReadPtr(world, 0x38)) {
        const char *name = *(const char * const *)((const BYTE *)world + 0x30);
        if (name && !IsBadReadPtr(name, 2)) return cguard_real_name(out, world);
    }
    memset(out, 0, 32);               /* an empty MSVC std::string: 16 bytes of buffer, size 0, capacity 15 */
    ((uint64_t *)out)[3] = 15;
    return out;
}
/* The same for the two reads the distance check makes on the player: GetTransform(entity) and GetPosition(out, transform). In Tipoca City they are never
 * reached during a load; with the station active in a ship they run while the player entity is still being replaced (a transform pointer of 1 was
 * seen, ScriptHook+0x3c4c0 called from CharacterCustomizer+0x1789e). An unreadable entity gives no transform, an unreadable transform gives a point
 * a billion units away, which is outside every station. */
typedef void *(*StationTransformFn)(void *entity);
typedef void *(*StationPositionFn)(float *out, void *transform);
static StationTransformFn cguard_real_transform;
static StationPositionFn cguard_real_position;
static void *cguard_safe_transform(void *entity) {
    if (cguard_real_transform && entity && !IsBadReadPtr((const BYTE *)entity + 0x88, 8)) return cguard_real_transform(entity);
    return NULL;
}
static void *cguard_safe_position(float *out, void *transform) {
    if (cguard_real_position && transform && !IsBadReadPtr((const BYTE *)transform + 0xa0, 12)) return cguard_real_position(out, transform);
    out[0] = out[1] = out[2] = 1e9f;
    return out;
}
static int cguard_swap_slot(BYTE *cc, DWORD rva, void *real, void *safe, const char *what) {
    void **slot = (void **)(cc + rva);
    if (!real || !*slot) return 0;                     /* the customizer has not bound its pointers yet */
    if (*slot != real) { say_text("customizer guard", what); return 1; }
    DWORD old;
    if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) return 1;
    *(volatile void **)slot = safe;
    VirtualProtect(slot, 8, old, &old);
    return 2;
}
static void cguard_guard_name(void) {
    static int done;
    if (done) return;
    BYTE *cc = module_at("CharacterCustomizer.dll", CUSTOM_STAMP), *h = module_at("ScriptHookLSWSS.dll", HOOK_STAMP);
    if (!cc || !h || IsBadReadPtr(cc + 0x36460, 8)) return;
    void *real_name = (void *)GetProcAddress((HMODULE)h, "GetWorldName");
    void *real_tf = (void *)GetProcAddress((HMODULE)h, "GetTransform");
    void *real_pos = (void *)GetProcAddress((HMODULE)h, "GetPosition");
    if (!*(void **)(cc + 0x363e0) || !*(void **)(cc + 0x36358) || !*(void **)(cc + 0x36460)) return;
    done = 1;
    cguard_real_name = (StationNameFn)real_name; cguard_real_transform = (StationTransformFn)real_tf; cguard_real_position = (StationPositionFn)real_pos;
    int a = cguard_swap_slot(cc, 0x363e0, real_name, (void *)cguard_safe_name, "GetWorldName is not the hook's: left alone");
    int b = cguard_swap_slot(cc, 0x36358, real_tf, (void *)cguard_safe_transform, "GetTransform is not the hook's: left alone");
    int c = cguard_swap_slot(cc, 0x36460, real_pos, (void *)cguard_safe_position, "GetPosition is not the hook's: left alone");
    char line[80]; snprintf(line, sizeof line, "customizer reads guarded (name %d, transform %d, position %d; 2 = guarded)", a, b, c);
    say_text("customizer guard", line);
}
