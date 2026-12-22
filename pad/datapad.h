// Created characters in the game's own Datapad character grid.
//
// Every character file under scripts/CharacterCustomizer (subfolders too) becomes its own row of the game's Characters table, named
// "CC:<path under that folder, no .dat>". The row's cells share the value objects of a donor character (the file's base prefab, for the icon
// art and name) and of a template row that passes the game's list filters, except CharacterClass (an object of a Civilian row: the game's own
// list builder then puts the row in "Extra", and "ALL CHARACTERS" concatenates the lists) and "Add to percentage" (false, so the completion
// totals do not change); BaseCharacter holds the row's own name, so a custom never joins its donor's outfit group, and DisplayStringID holds the file's own
// name (the shown text), so a custom is told apart from its donor. Choosing the icon calls the game's load(this, player, A, B); *B is the row name, and a "CC:" name loads the file
// through load_character() (the customizer's free-play loader) instead of the native swap.
//
// Hooks (all behind scripts/LSWSSPad.ini [DATAPAD] Enabled=1; default on):
//   exe+0x519eb0   FUN_140519eb0(collection)   builds the per-category lists: rows are made BEFORE it runs, so the lists include them
//   exe+0x19f8dc0  FUN_1419f8dc0(grid)         grid activation: rescans the folder, makes rows for new files, asks the game to rebuild the lists
//   exe+0x19ee8e0  load(this, player, A, B)    the click
// Calls (checked against their first bytes): AddEntry exe+0x157c6a0, table-changed handler exe+0x51e690.
// Findings and tests: docs/research/datapad-character-grid.md, tests/test_probe_addresses.py in the modding workspace.
#ifndef DATAPAD_GAME_STAMP /* tests override these */
#define DATAPAD_GAME_STAMP 0x641b2456u
#define DATAPAD_LOAD_RVA 0x19ee8e0
#define DATAPAD_BUILDER_RVA 0x519eb0
#define DATAPAD_GRIDACT_RVA 0x19f8dc0
#define DATAPAD_SELCAT_RVA 0x19f1e30
#endif
#define DATAPAD_PROLOGUE 19
#define DATAPAD_SELCAT_PROLOGUE 16
#define DATAPAD_ADD_ENTRY_RVA 0x157c6a0
#define DATAPAD_CHANGED_RVA 0x51e690
#define DATAPAD_GET_HIGHLIGHTED_RVA 0x12804a0
#define DATAPAD_NOTIFY_RVA 0x11021d0
#define DATAPAD_MAKE_REF_RVA 0xc011b0
#define DATAPAD_LIST_ADD_RVA 0x51e760
#define DATAPAD_RELEASE_RVA 0x2de8880
#define DATAPAD_CLASS_NAME "CreatedCharacters"
#define DATAPAD_MAX 400
#define DATAPAD_PREFIX "CC:"
#define DATAPAD_INI ".\\scripts\\LSWSSPad.ini"
/* Per-frame budget of the registry walks. 3 ms a frame was felt as constant lag on slower CPUs (reported 2026-12-20), and the walk
 * restarts whenever the registry shrinks, so it never really ended there. 0.75 ms still finds the buttons within seconds. */
#define DATAPAD_SLICE_MS 0.75

/* mov rax,rsp; push rdi; push r12; push r13; push r14; push r15; sub rsp,0x90 */
static const BYTE datapad_load_prologue[DATAPAD_PROLOGUE] = {
    0x48,0x8b,0xc4, 0x57, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57, 0x48,0x81,0xec,0x90,0x00,0x00,0x00};
/* push rdi; push r14; push r15; sub rsp,0x40; mov qword [rsp+0x20],-2 */
static const BYTE datapad_builder_prologue[DATAPAD_PROLOGUE] = {
    0x40,0x57, 0x41,0x56, 0x41,0x57, 0x48,0x83,0xec,0x40, 0x48,0xc7,0x44,0x24,0x20,0xfe,0xff,0xff,0xff};
/* mov rax,rsp; push rdi; sub rsp,0x90; mov qword [rax-0x30],-2 */
static const BYTE datapad_gridact_prologue[DATAPAD_PROLOGUE] = {
    0x48,0x8b,0xc4, 0x57, 0x48,0x81,0xec,0x90,0x00,0x00,0x00, 0x48,0xc7,0x40,0xd0,0xfe,0xff,0xff,0xff};
/* push rbx; sub rsp,0x20; cmp byte [rcx+0x3f0],0; mov rbx,rcx (the je after it is not copied) */
static const BYTE datapad_selcat_prologue[DATAPAD_SELCAT_PROLOGUE] = {
    0x40,0x53, 0x48,0x83,0xec,0x20, 0x80,0xb9,0xf0,0x03,0x00,0x00,0x00, 0x48,0x8b,0xd9};
static const BYTE datapad_get_highlighted_head[] = {0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9};
static const BYTE datapad_notify_head[] = {0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x01,0x48,0x8b,0xf9};
static const BYTE datapad_make_ref_head[] = {0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x41,0x8b,0xf8};
static const BYTE datapad_list_add_head[] = {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20};
static const BYTE datapad_release_head[] = {0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x56,0x48,0x83,0xec,0x20};
static const BYTE datapad_add_entry_head[] = {0x48,0x83,0xec,0x38,0x48,0x85,0xd2,0x74,0x24};
static const BYTE datapad_changed_head[] = {0x40,0x57,0x48,0x83,0xec,0x30,0x48,0xc7,0x44,0x24,0x20,0xfe};

/* ---- pure helpers (no game memory): unit-tested in tests/datapad_hook ---- */

/* The game's name hash (FUN_1400b7440): FNV-1 (multiply, then xor), letters upper-cased, `char` sign-extended like the game does. */
static uint32_t datapad_hash(const char *name) {
    uint32_t h = 0x811c9dc5u;
    for (; *name; name++) {
        uint32_t c = (uint32_t)(int)(signed char)*name;
        if (c - 0x61u <= 0x19u) c -= 0x20u;
        h = c ^ (h * 0x01000193u);
    }
    return h;
}

/* Base character name of a character file: the last component of its first quoted field, without the extension
 * ("Chars/Minifig/Anakin/Anakin_Padawan.prefab_baked" -> "Anakin_Padawan"). Returns 0 when there is none. */
static int datapad_prefab_name(const char *text, size_t n, char *out, size_t cap) {
    size_t i = 0;
    while (i < n && text[i] != '"') i++;
    size_t a = ++i;
    while (i < n && text[i] != '"') i++;
    if (a >= n || i >= n || i == a) return 0;
    size_t b = i, slash = a;
    for (size_t k = a; k < b; k++) if (text[k] == '/' || text[k] == '\\') slash = k + 1;
    size_t dot = b;
    for (size_t k = slash; k < b; k++) if (text[k] == '.') { dot = k; break; }
    if (dot <= slash || dot - slash >= cap) return 0;
    memcpy(out, text + slash, dot - slash);
    out[dot - slash] = 0;
    return 1;
}

/* Drops the last "_segment" of a prefab name (outfit or variant suffix): "rey_ep9_orangesaber" -> "rey_ep9". Returns 0 when there is none left to drop. */
static int datapad_trim_variant(char *name) {
    char *u = strrchr(name, '_');
    if (!u || u == name) return 0;
    *u = 0;
    return 1;
}

/* Prefab names whose Characters row has another name (the game data spells the Ahsoka prefab "ashokatano", the row is "AhsokaTano"). NULL when none. */
static const char *datapad_row_alias(const char *prefab) {
    static const char *const pairs[][2] = { {"ashokatano", "AhsokaTano"} };
    for (size_t i = 0; i < sizeof pairs / sizeof *pairs; i++) if (!_stricmp(prefab, pairs[i][0])) return pairs[i][1];
    return NULL;
}

/* A path that may be used: relative, forward slashes only, no "..", no drive. */
static int datapad_safe_rel(const char *rel) {
    if (!*rel || rel[0] == '/' || strstr(rel, "..") || strchr(rel, ':') || strchr(rel, '\\')) return 0;
    for (const char *p = rel; *p; p++) if ((unsigned char)*p < 32 || *p == '"') return 0;
    return 1;
}

typedef struct { char rel[MAX_PATH]; char name[MAX_PATH + 4]; int row; int gone; int pending; } DatapadFile;   /* gone: the file was deleted, its row stays in the table but is hidden; pending: no donor row yet (DLC rows may join the table later) */
static DatapadFile datapad_files[DATAPAD_MAX];
static int datapad_file_count;

/* Collects every .dat under `root` (with trailing slash, e.g. "scripts/CharacterCustomizer/") recursively. `rel` is the path below
 * `root`, "" at the top. Folders that are links are skipped. Returns the number of files found so far. */
static int datapad_scan(const char *root, const char *rel, int depth, DatapadFile *out, int cap, int count) {
    char pattern[MAX_PATH * 2];
    if (depth > 6 || snprintf(pattern, sizeof pattern, "%s%s*", root, rel) >= (int)sizeof pattern) return count;
    WIN32_FIND_DATAA f;
    HANDLE h = FindFirstFileA(pattern, &f);
    if (h == INVALID_HANDLE_VALUE) return count;
    do {
        if (!strcmp(f.cFileName, ".") || !strcmp(f.cFileName, "..") || (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        char sub[MAX_PATH];
        if (snprintf(sub, sizeof sub, "%s%s", rel, f.cFileName) >= (int)sizeof sub) continue;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            char deeper[MAX_PATH];
            if (snprintf(deeper, sizeof deeper, "%s/", sub) < (int)sizeof deeper) count = datapad_scan(root, deeper, depth + 1, out, cap, count);
            continue;
        }
        size_t n = strlen(sub);
        if (n < 5 || _stricmp(sub + n - 4, ".dat") || count >= cap) continue;
        sub[n - 4] = 0;
        if (!datapad_safe_rel(sub) || strlen(sub) + sizeof DATAPAD_PREFIX >= sizeof out[count].name) continue;
        snprintf(out[count].rel, sizeof out[count].rel, "%s", sub);
        snprintf(out[count].name, sizeof out[count].name, DATAPAD_PREFIX "%s", sub);
        out[count].row = -1;
        out[count].gone = 0;
        count++;
    } while (FindNextFileA(h, &f));
    FindClose(h);
    return count;
}

/* The list order is the order of datapad_files, so it is sorted by path, ignoring case: files of one pack stay together and the order no longer depends
 * on how the file system lists them. */
static int datapad_cmp(const void *x, const void *y) {
    int c = _stricmp(((const DatapadFile *)x)->rel, ((const DatapadFile *)y)->rel);
    return c ? c : strcmp(((const DatapadFile *)x)->rel, ((const DatapadFile *)y)->rel);
}
static void datapad_sort(DatapadFile *files, int count) { if (count > 1) qsort(files, (size_t)count, sizeof *files, datapad_cmp); }

/* ---- the game's tables (layout measured in game: see the research note) ---- */
typedef void *(*datapad_add_entry_fn)(void *table, const char *name, const void *guid);
typedef uint64_t (*datapad_load_fn)(void *self, int player, void *a, void **b);
typedef void (*datapad_builder_fn)(void *collection);
typedef void (*datapad_gridact_fn)(void *grid);
typedef void (*datapad_selcat_fn)(void *grid);
static datapad_load_fn datapad_load_original;
static datapad_builder_fn datapad_builder_original;
static datapad_gridact_fn datapad_gridact_original;
static datapad_selcat_fn datapad_selcat_original;
static volatile LONG datapad_busy;
static char datapad_donor_default[64];

/* IsBadReadPtr costs ~10 us each in Wine and the entity registry has ~100k items: inside a registry walk (dp_fast_begin/end) a region found readable by
 * VirtualQuery is remembered, so the next pointers in it cost two compares. The cache is dropped when the walk ends (memory can be freed between frames). */
static const BYTE *dp_cache_lo, *dp_cache_hi;
static int dp_fast;
static void dp_fast_begin(void) { dp_fast = 1; dp_cache_lo = dp_cache_hi = NULL; }
static void dp_fast_end(void) { dp_fast = 0; dp_cache_lo = dp_cache_hi = NULL; }
static int dp_readable(const void *p, size_t n) {
    if (!p) return 0;
    if (!dp_fast) return !IsBadReadPtr(p, n);
    const BYTE *b = p;
    if ((uintptr_t)p < 0x10000 || (uintptr_t)p >= 0x7fffffff0000ull || n > 0x10000000) return 0;   /* -1 and kernel-range values: VirtualQuery must not see them */
    if (b >= dp_cache_lo && b + n <= dp_cache_hi && b + n >= b) return 1;
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery(p, &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
        !(mi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) return 0;
    const BYTE *lo = mi.BaseAddress, *hi = lo + mi.RegionSize;
    if (b + n > hi) return 0;
    dp_cache_lo = lo; dp_cache_hi = hi;
    return 1;
}

/* Millisecond timer for [DATAPAD] Timing=1 (logs how long each phase of the grid activation takes, to find what makes the tab switch slow). */
static double dp_now(void) {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}
static int dp_timing(void) {
    static int on = -1;
    if (on < 0) on = GetPrivateProfileIntA("DATAPAD", "Timing", 0, DATAPAD_INI) == 1;
    return on;
}
static void dp_lap(const char *what, double *t) {
    double n = dp_now();
    if (dp_timing()) { char v[96]; snprintf(v, sizeof v, "%.2f ms", n - *t); say_text(what, v); }
    *t = n;
}

/* Row or column index by name from a name tree whose sentinel is at `head` (S+0xc0 rows, S+0x50 columns); -1 when absent. */
static int dp_find(const BYTE *head, const char *name) {
    const BYTE *node = dp_readable(head + 0x10, 8) ? *(const BYTE * const *)(head + 0x10) : NULL, *best = head;
    uint32_t h = datapad_hash(name);
    /* Bounded: a balanced tree is far shallower than 64. Freed memory (a scene that was unloaded) can hold a cycle, and this runs on the game thread. */
    for (int depth = 0; depth < 64 && node && dp_readable(node, 0x28); depth++) {
        if (*(const uint32_t *)(node + 0x20) < h) node = *(const BYTE * const *)node;
        else { best = node; node = *(const BYTE * const *)(node + 8); }
    }
    if (best == head || h < *(const uint32_t *)(best + 0x20)) return -1;
    return (int)*(const uint32_t *)(best + 0x24);
}
static int dp_row(const BYTE *table, const char *name) { return dp_find(table + 0x18 + 0xc0, name); }
static int dp_col(const BYTE *table, const char *name) { return dp_find(table + 0x18 + 0x50, name); }
static long dp_rows(const BYTE *table) { return (*(const long long *)(table + 0x50) - *(const long long *)(table + 0x48)) / 0x30; }
static BYTE **dp_cells(const BYTE *table, int row) {
    const BYTE *grid = *(const BYTE * const *)(table + 0x140);
    if (!dp_readable(grid + (size_t)row * 0x18, 0x18)) return NULL;
    return *(BYTE ***)(grid + (size_t)row * 0x18);
}
/* Cell value object of (row, column), or NULL. A cell is 16 bytes {object, column descriptor}. */
static const BYTE *dp_obj(const BYTE *table, int row, int col) {
    BYTE **cells = dp_cells(table, row);
    if (!cells || !dp_readable((BYTE *)cells + (size_t)col * 16, 8)) return NULL;
    const BYTE *obj = *(const BYTE * const *)((BYTE *)cells + (size_t)col * 16);
    return dp_readable(obj, 0x40) ? obj : NULL;
}

/* The Characters row whose portrait the file uses: its base prefab (alias, exact name, then without trailing variant segments); -1 when the table has none yet. */
static int dp_donor_row(const BYTE *characters, const DatapadFile *f) {
    char path[MAX_PATH], text[512], prefab[96];
    if (snprintf(path, sizeof path, ROOT "%s.dat", f->rel) >= (int)sizeof path) return -1;
    FILE *in = fopen(path, "rb");
    if (!in) return -1;
    size_t n = fread(text, 1, sizeof text, in);
    fclose(in);
    if (!datapad_prefab_name(text, n, prefab, sizeof prefab)) return -1;
    char shown[96];
    memcpy(shown, prefab, sizeof shown);
    const char *alias = datapad_row_alias(prefab);
    int d = dp_row(characters, alias ? alias : prefab);
    while (d < 0 && datapad_trim_variant(prefab)) d = dp_row(characters, prefab);
    if (dp_timing()) say_text(d >= 0 ? "datapad icon donor" : "datapad icon donor missing", shown);
    return d;
}

/* Makes the row of file `f` (once); returns 1 when it was created now. */
static int dp_make_row(BYTE *exe, BYTE *characters, DatapadFile *f, int tmpl, int fallback, const BYTE *civilian,
                       const BYTE *collected, const BYTE *no_pct, const BYTE *no_new) {
    static const BYTE zero_guid[16];
    int existing = dp_row(characters, f->name);
    if (existing >= 0) {
        f->row = existing;
        if (!f->pending) return 0;
        /* the donor was not in the table when the row was made: take its icon now that it may be */
        int d = dp_donor_row(characters, f);
        BYTE **mine = d >= 0 ? dp_cells(characters, existing) : NULL;
        if (!mine) return 0;
        static const char *late[] = {"IconFileName", "CharacterBaseNameID"};
        for (int i = 0; i < 2; i++) {
            int c = dp_col(characters, late[i]);
            const BYTE *obj = c >= 0 ? dp_obj(characters, d, c) : NULL;
            if (obj) *(const BYTE **)((BYTE *)mine + (size_t)c * 16) = obj;
        }
        f->pending = 0;
        say_text("datapad icon donor found late", f->name);
        return 1;
    }
    /* the donor: the file's base character, when the table has it */
    int donor = dp_donor_row(characters, f);
    if (donor < 0) { donor = fallback; f->pending = 1; }
    ((datapad_add_entry_fn)(void *)(exe + DATAPAD_ADD_ENTRY_RVA))(characters, f->name, zero_guid);
    f->row = dp_row(characters, f->name);
    if (f->row < 0) return 0;
    const BYTE *cols = *(const BYTE * const *)(characters + 0x30), *cols_end = *(const BYTE * const *)(characters + 0x38);
    long ncols = (cols_end - cols) / 0x48;
    BYTE **mine = dp_cells(characters, f->row);
    /* BaseCharacter is NOT taken from the donor: the game groups rows with the same BaseCharacter as outfits of one character, which made
     * every custom an "option" of its donor. Each row gets its own name there, written into the empty string object AddEntry made. */
    static const char *from_donor[] = {"IconFileName", "CharacterBaseNameID"};
    int donor_col[8], nd = 0, cc = dp_col(characters, "CharacterClass"), st = dp_col(characters, "Collect State"), pct = dp_col(characters, "Add to percentage");
    int base = dp_col(characters, "BaseCharacter"), isnew = dp_col(characters, "IsNew"), disp = dp_col(characters, "DisplayStringID"), desc = dp_col(characters, "DescriptionStringID");
    BYTE *own = base >= 0 ? *(BYTE **)((BYTE *)mine + (size_t)base * 16) : NULL;
    if (own && dp_readable(own, 0x30)) {
        const BYTE *rec = *(const BYTE * const *)(characters + 0x48) + (size_t)f->row * 0x30;
        const char *text = *(const char * const *)rec;
        if (text && dp_readable(text, 2)) {
            *(const char **)(own + 0x18) = text;
            *(uint16_t *)(own + 0x20) = *(const uint16_t *)(rec + 8);
            *(uint16_t *)(own + 0x22) = *(const uint16_t *)(rec + 8);
        }
    }
    for (size_t i = 0; i < sizeof from_donor / sizeof *from_donor; i++) { int c = dp_col(characters, from_donor[i]); if (c >= 0) donor_col[nd++] = c; }
    /* The name shown is the file's own name, used as the text key itself (the game has no translation for it, so it shows the key). Persistent buffer: never freed. */
    BYTE *own_name = disp >= 0 ? *(BYTE **)((BYTE *)mine + (size_t)disp * 16) : NULL;
    if (own_name && dp_readable(own_name, 0x30)) {
        const char *slash = strrchr(f->rel, '/');
        char *label = _strdup(slash ? slash + 1 : f->rel);
        if (label && strlen(label) < 0x7fff) {
            *(const char **)(own_name + 0x18) = label;
            *(uint16_t *)(own_name + 0x20) = (uint16_t)(strlen(label) + 1);
            *(uint16_t *)(own_name + 0x22) = (uint16_t)(strlen(label) + 1);
        }
    }
    for (long c = 0; c < ncols; c++) {
        const BYTE *obj = dp_obj(characters, tmpl, (int)c);
        for (int i = 0; i < nd; i++) if (donor_col[i] == c) { const BYTE *d = dp_obj(characters, donor, (int)c); if (d) obj = d; }
        if (c == cc) obj = civilian;
        if (c == st) continue;   /* keep the row's own default object: it is filled by datapad_apply_state(), never shared with a real character */
        if (c == pct) obj = no_pct;
        if (c == isnew && no_new) obj = no_new;
        if (c == base || c == disp || c == desc) continue;   /* keep the row's own objects (own name, empty description) */
        if (obj) *(const BYTE **)((BYTE *)mine + (size_t)c * 16) = obj;
    }
    return 1;
}

/* The game rewrites the Collect State of rows it has no save for (ours) to Locked when it applies the save, after they were made. Keep every custom row
 * "Collected" (2) by copying the value and the member GUID (+0x18, 20 bytes) of a collected object into the row's OWN object. `source` is any row's object
 * whose value is 2; it is only read. Cheap enough to run every frame while the Datapad is open. */
static BYTE datapad_collected_snapshot[20];   /* value 2 + member GUID, taken once from a collected row so the shared object is never read again */
static int datapad_have_snapshot;
static void datapad_apply_state(BYTE *characters) {
    int st = dp_col(characters, "Collect State");
    if (st < 0 || !datapad_have_snapshot) return;
    for (int i = 0; i < datapad_file_count; i++) {
        int row = datapad_files[i].row;
        if (row < 0) continue;
        BYTE *own = (BYTE *)dp_obj(characters, row, st);
        if (own && *(volatile uint32_t *)(own + 0x18) != 2) memcpy(own + 0x18, datapad_collected_snapshot, 20);
    }
}

/* Scans the folder and makes a row for every file that has none. Returns how many rows were created. Runs on the game thread. */
static int datapad_ensure_rows(BYTE *exe, BYTE *collection) {
    BYTE *characters = dp_readable(collection + 400, 8) ? *(BYTE **)(collection + 400) : NULL;
    if (!characters || !dp_readable(characters, 0x150)) return 0;
    if (memcmp(exe + DATAPAD_ADD_ENTRY_RVA, datapad_add_entry_head, sizeof datapad_add_entry_head)) return 0;
    /* Rescan, and keep the rows of files that vanished (a table row cannot be deleted): they are hidden from every list, and come back if the file does. */
    static DatapadFile before[DATAPAD_MAX];
    int nbefore = datapad_file_count, changed = 0;
    memcpy(before, datapad_files, sizeof(DatapadFile) * (size_t)nbefore);
    datapad_file_count = datapad_scan(ROOT, "", 0, datapad_files, DATAPAD_MAX, 0);
    datapad_sort(datapad_files, datapad_file_count);
    for (int i = 0; i < datapad_file_count; i++)
        for (int j = 0; j < nbefore; j++) if (before[j].gone && !strcmp(before[j].name, datapad_files[i].name)) { changed++; break; }
    for (int j = 0; j < nbefore; j++) {
        int still = 0;
        for (int i = 0; i < datapad_file_count && !still; i++) still = !strcmp(before[j].name, datapad_files[i].name);
        if (still || datapad_file_count >= DATAPAD_MAX) continue;
        datapad_files[datapad_file_count] = before[j];
        if (!before[j].gone) changed++;
        datapad_files[datapad_file_count++].gone = 1;
    }
    if (!datapad_file_count) return 0;
    int tmpl = dp_row(characters, "KitFisto"), fallback = dp_row(characters, datapad_donor_default);
    int cc = dp_col(characters, "CharacterClass"), st = dp_col(characters, "Collect State"), pct = dp_col(characters, "Add to percentage");
    if (tmpl < 0 || fallback < 0 || cc < 0 || st < 0 || pct < 0) { say("datapad: table rows/columns missing", 0); return 0; }
    int isnew_col = dp_col(characters, "IsNew");
    /* The shared cell objects live as long as the table: found once per table instead of walking every row on each opening. */
    static const BYTE *cache_table, *civilian, *collected, *no_pct, *no_new;
    if (cache_table != characters) {
        long rows = dp_rows(characters);
        civilian = collected = no_pct = no_new = NULL;
        for (long r = 0; r < rows && !(civilian && collected && no_pct && (no_new || isnew_col < 0)); r++) {
            const BYTE *x = dp_obj(characters, (int)r, cc), *y = dp_obj(characters, (int)r, st), *z = dp_obj(characters, (int)r, pct);
            const BYTE *w = isnew_col >= 0 ? dp_obj(characters, (int)r, isnew_col) : NULL;
            if (!no_new && w && *(const BYTE *)(w + 0x18) == 0) no_new = w;
            if (!civilian && x && *(const uint32_t *)(x + 0x18) == 9) civilian = x;
            if (!collected && y && *(const uint32_t *)(y + 0x18) == 2) collected = y;
            if (!no_pct && z && *(const BYTE *)(z + 0x18) == 0) no_pct = z;
        }
        if (civilian && collected && no_pct) cache_table = characters;
    }
    if (!civilian || !collected || !no_pct) { say("datapad: donor cell objects missing", 0); return 0; }
    if (!datapad_have_snapshot && *(const uint32_t *)(collected + 0x18) == 2) { memcpy(datapad_collected_snapshot, collected + 0x18, 20); datapad_have_snapshot = 1; }
    int made = 0;
    for (int i = 0; i < datapad_file_count; i++) {
        if (datapad_files[i].gone) { datapad_files[i].row = dp_row(characters, datapad_files[i].name); continue; }
        made += dp_make_row(exe, characters, &datapad_files[i], tmpl, fallback, civilian, collected, no_pct, no_new);
    }
    datapad_apply_state(characters);
    if (made) say("datapad: character rows made", (unsigned)made);
    if (changed) say("datapad: files removed or back", (unsigned)changed);
    return made + changed;   /* nonzero: the lists must be rebuilt */
}

/* ---- ScriptHook helpers: entities (the buttons of the category list) ---- */
typedef struct { union { char buf[16]; char *ptr; }; uint64_t size, cap; } DatapadString;
static void *(*datapad_hook_new)(size_t);
/* Long strings (> 15) get a buffer from the hook's own operator new: the hook's functions free them (voiceswap.c does the same). */
static int datapad_string(DatapadString *s, const char *text) {
    size_t n = strlen(text);
    memset(s, 0, sizeof *s);
    if (n <= 15) { memcpy(s->buf, text, n + 1); s->size = n; s->cap = 15; return 1; }
    s->ptr = datapad_hook_new ? datapad_hook_new(n + 1) : NULL;
    if (!s->ptr) return 0;
    memcpy(s->ptr, text, n + 1);
    s->size = n; s->cap = n;
    return 1;
}
static const char *datapad_entity_name(const BYTE *e) {
    const char *n = dp_readable(e + 0x60, 8) ? *(const char * const *)(e + 0x60) : NULL;
    return dp_readable(n, 2) ? n : "";
}
static void *(*datapad_find_component)(void *, DatapadString *);
static void *(*datapad_clone)(void *);
static void (*datapad_set_name)(void *, DatapadString *);
static void (*datapad_set_parent)(void *, void *);
static void (*datapad_on_game_thread)(void (*)(void));
static void (*datapad_disable)(void *);
static const BYTE *datapad_registry_items;
static int datapad_registry_count;

static int datapad_bind_hook(void) {
    if (datapad_clone) return 1;
    BYTE *hook = module_at("ScriptHookLSWSS.dll", HOOK_STAMP);
    if (!hook) return 0;
    datapad_hook_new = (void *(*)(size_t))(void *)(hook + 0x4841c);
    HMODULE m = (HMODULE)hook;
    datapad_find_component = (void *(*)(void *, DatapadString *))(void *)GetProcAddress(m, "FindComponentByTypeName");
    datapad_set_name = (void (*)(void *, DatapadString *))(void *)GetProcAddress(m, "SetName");
    datapad_set_parent = (void (*)(void *, void *))(void *)GetProcAddress(m, "SetEntityParent");
    datapad_on_game_thread = (void (*)(void (*)(void)))(void *)GetProcAddress(m, "GameMainThreadCallFunc");
    datapad_disable = (void (*)(void *))(void *)GetProcAddress(m, "Disable");
    void *(*clone)(void *) = (void *(*)(void *))(void *)GetProcAddress(m, "Clone");
    if (!datapad_disable || !datapad_find_component || !datapad_set_name || !datapad_set_parent || !datapad_on_game_thread || !clone) return 0;
    const BYTE *reg = *(const BYTE * const *)(hook + 0x5cfa8); /* the hook's entity registry */
    if (!dp_readable(reg + 0x60, 0x20)) return 0;
    datapad_clone = clone;
    return 1;
}
/* The registry's items are 16 bytes; the first word is the entity. Refreshed on every use (the array moves). */
static void datapad_registry(void) {
    BYTE *hook = module_at("ScriptHookLSWSS.dll", HOOK_STAMP);
    const BYTE *reg = hook ? *(const BYTE * const *)(hook + 0x5cfa8) : NULL;
    datapad_registry_items = dp_readable(reg + 0x60, 0x20) ? *(const BYTE * const *)(reg + 0x68) : NULL;
    datapad_registry_count = datapad_registry_items ? *(const int *)(reg + 0x74) : 0;
}
static const BYTE *datapad_item(int i) {
    const BYTE *e = dp_readable(datapad_registry_items + (size_t)i * 16, 8) ? *(const BYTE * const *)(datapad_registry_items + (size_t)i * 16) : NULL;
    return dp_readable(e, 0x70) ? e : NULL;
}

/* One set per Datapad layer (player 1 and 2): the container of the buttons and our clone. */
typedef struct { const BYTE *parent, *clone; } DatapadSet;
static DatapadSet datapad_sets[4];
/* Where in the registry each clone's own children start: the clone's entities are appended at the end of the registry when it is made, so the label
 * is searched from there first (found in the next frame) instead of from entry 0 (seconds of slices). Falls back to a full pass if not found. */
static const BYTE *datapad_mark_clone[8];
static int datapad_mark_pos[8], datapad_mark_next;
static int datapad_set_count;
static int datapad_class_index = 10;   /* row of the new category in CharacterClasses (10: the game has ten classes) */
static void *datapad_grid;            /* the grid component of the scene in use (set by its hooks) */
static const void *datapad_grid_vtable, *datapad_grid_first;   /* what the grid and the registry looked like when it was set */
static volatile LONG datapad_tick_on;

/* The registry (~100k entities) is read a slice per frame (a few ms), from the first frame of the game on: by the time the Datapad opens, its buttons are
 * usually found already. The registry only grows while a scene lives: the cursor keeps its place, and a changed first entry or a smaller count
 * (registry rebuilt) starts again. */
static const BYTE *datapad_nine[16], *datapad_ten[16], *datapad_first;
static int datapad_n9, datapad_n10, datapad_upto;
static void datapad_scan_slice(double budget_ms) {
    if (!datapad_bind_hook()) return;
    datapad_registry();
    const BYTE *item0 = datapad_registry_count ? datapad_item(0) : NULL;
    if (item0 != datapad_first || datapad_registry_count < datapad_upto) { datapad_n9 = datapad_n10 = datapad_upto = 0; datapad_first = item0; }
    dp_fast_begin();
    for (int i = 0; i < datapad_n9; i++) if (!dp_readable(datapad_nine[i], 0x70) || strcmp(datapad_entity_name(datapad_nine[i]), "CharacterClassFilter_9")) datapad_nine[i--] = datapad_nine[--datapad_n9];
    for (int i = 0; i < datapad_n10; i++) if (!dp_readable(datapad_ten[i], 0x70) || strcmp(datapad_entity_name(datapad_ten[i]), "CharacterClassFilter_10")) datapad_ten[i--] = datapad_ten[--datapad_n10];
    double t0 = dp_now();
    while (datapad_upto < datapad_registry_count) {
        for (int c = 0; c < 256 && datapad_upto < datapad_registry_count; c++, datapad_upto++) {
            const BYTE *e = datapad_item(datapad_upto);
            if (!e) continue;
            const char *name = datapad_entity_name(e);
            if (datapad_n9 < 16 && !strcmp(name, "CharacterClassFilter_9")) datapad_nine[datapad_n9++] = e;
            else if (datapad_n10 < 16 && !strcmp(name, "CharacterClassFilter_10")) datapad_ten[datapad_n10++] = e;
        }
        if (dp_now() - t0 > budget_ms) break;
    }
    dp_fast_end();
}

/* Makes sure every Datapad layer has an eleventh button, cloned from CharacterClassFilter_9 (the "Extra" button): the layout puts it between
 * "Extra" and "ALL". Cheap (no registry walk). Runs on the game thread. */
static int datapad_live_files(void) {
    int n = 0;
    for (int i = 0; i < datapad_file_count; i++) n += !datapad_files[i].gone;
    return n;
}
/* Top of an entity's parent chain (its Datapad layer root). */
static const BYTE *datapad_top(const BYTE *e) {
    for (int i = 0; i < 64 && dp_readable(e, 0x70); i++) {
        const BYTE *up = *(const BYTE * const *)(e + 0x38);
        if (!up) break;
        e = up;
    }
    return e;
}
/* The grid belongs to a scene: leaving to the main menu (or changing level) frees it, and freed memory stays readable. Reported 2026-12-22: the game
 * froze on "back to main menu" (the tick walked the freed grid's tables every frame). The pointer is dropped as soon as the registry is rebuilt
 * (its first entity changes or it empties) or the grid's vtable is gone. */
static void datapad_set_grid(void *grid) {
    datapad_registry();
    datapad_grid = grid;
    datapad_grid_vtable = grid && dp_readable(grid, 8) ? *(const void * const *)grid : NULL;
    datapad_grid_first = datapad_registry_count ? datapad_item(0) : NULL;
}
static int datapad_grid_live(void) {
    if (!datapad_grid) return 0;
    datapad_registry();
    const void *first = datapad_registry_count ? datapad_item(0) : NULL;
    if (!first || first != datapad_grid_first || !dp_readable(datapad_grid, 8) || *(const void * const *)datapad_grid != datapad_grid_vtable) {
        datapad_grid = NULL;
        datapad_set_count = 0;   /* the sets point into the same scene */
        say("datapad: scene unloaded, grid dropped", 1);
        return 0;
    }
    return 1;
}
static void datapad_sync_buttons(void) {
    /* No character file: no button. A category with an empty list shows the "Extra" list again and the grid stalls on it (reported on a clean install). */
    if (!datapad_live_files() || !datapad_bind_hook()) return;
    int found = 0;
    DatapadSet sets[4];
    for (int i = 0; i < datapad_n9 && found < 4; i++) {
        const BYTE *e = datapad_nine[i];
        const BYTE *parent = *(const BYTE * const *)(e + 0x38);
        if (!dp_readable(parent, 0x70) || strcmp(datapad_entity_name(parent), "FilterMenu")) continue;
        const BYTE *mine = NULL;
        for (int k = 0; k < datapad_n10 && !mine; k++) if (*(const BYTE * const *)(datapad_ten[k] + 0x38) == parent) mine = datapad_ten[k];
        if (!mine && datapad_upto < datapad_registry_count) continue;   /* the scan restarted and has not reached our clone yet: cloning now would stack copies */
        /* Patched scene (DatLoader/UI/SCENES/DATAPAD/): the game already created CharacterClassFilter_10 under the scene root; it is moved under this
         * FilterMenu, in the same Datapad layer (same top entity). Without the patched scene nothing is found and the button is cloned as before. */
        for (int k = 0; k < datapad_n10 && !mine; k++) {
            const BYTE *t = datapad_ten[k];
            if (!dp_readable(t, 0x70) || *(const BYTE * const *)(t + 0x38) == parent || datapad_top(t) != datapad_top(parent)) continue;
            datapad_set_parent((void *)t, (void *)parent);
            mine = t;
            say("datapad: native button moved under FilterMenu", (unsigned)found);
        }
        if (!mine) {
            datapad_registry();
            int mark = datapad_registry_count;
            void *copy = datapad_clone((void *)e);
            if (!copy) continue;
            datapad_mark_clone[datapad_mark_next & 7] = (const BYTE *)copy;
            datapad_mark_pos[datapad_mark_next & 7] = mark > 64 ? mark - 64 : 0;
            datapad_mark_next++;
            DatapadString nm;
            if (datapad_string(&nm, "CharacterClassFilter_10")) datapad_set_name(copy, &nm);
            datapad_set_parent(copy, (void *)parent);
            mine = copy;
            if (datapad_n10 < 16) datapad_ten[datapad_n10++] = copy;
            say("datapad: category button cloned", (unsigned)found);
        }
        sets[found].parent = parent; sets[found].clone = mine; found++;
    }
    memcpy(datapad_sets, sets, sizeof sets);
    datapad_set_count = found;
}

/* ---- the new button's own label and count ----
 * The clone's children are real copies, but their entities are not in the registry; their TtGuiText COMPONENTS are. A TtGuiText keeps its shown text as a
 * char* (label "FilterLabel": +0xe0; count "Label" under "DP_FliterTally": +0xd0, with a size pair at +0xd8). The count is rewritten by the game's tally
 * component, so both are written again every frame. */
static const char *datapad_rtti(const BYTE *obj) {
    BYTE *exe = (BYTE *)GetModuleHandleA(NULL);
    const BYTE *vt = dp_readable(obj, 8) ? *(const BYTE * const *)obj : NULL;
    const BYTE *col = dp_readable(vt ? vt - 8 : NULL, 8) ? *(const BYTE * const *)(vt - 8) : NULL;
    if (!dp_readable(col, 16) || *(const uint32_t *)col > 1) return "?";
    const char *name = (const char *)(exe + *(const uint32_t *)(col + 12) + 0x10);
    return dp_readable(name, 4) ? name : "?";
}
static const char datapad_label_string[] = "Created Characters";   /* in this pinned DLL: the game keeps pointing at it */
static const BYTE *datapad_label_text[4], *datapad_tally_ref[4], *datapad_hidden[4];
/* Finds the two TtGuiText components of clone `clone` in the registry. */
static int datapad_resolve_pos[4];
static const BYTE *datapad_resolve_clone[4];
static int datapad_resolve_full[4];
static int datapad_mark_of(const BYTE *clone) {
    for (int i = 0; i < 8; i++) if (datapad_mark_clone[i] == clone) return datapad_mark_pos[i];
    return 0;
}
static void datapad_resolve_texts(int k) {
    const BYTE *clone = datapad_sets[k].clone;
    if (datapad_resolve_clone[k] != clone) { datapad_resolve_clone[k] = clone; datapad_resolve_pos[k] = datapad_mark_of(clone); datapad_resolve_full[k] = 0; datapad_label_text[k] = datapad_tally_ref[k] = NULL; }
    datapad_registry();
    dp_fast_begin();
    double t0 = dp_now();
    int pos = datapad_resolve_pos[k];
    for (int c = 0; pos < datapad_registry_count && !(datapad_label_text[k] && datapad_tally_ref[k]); pos++, c++) {
        if ((c & 255) == 255 && dp_now() - t0 > DATAPAD_SLICE_MS) break;   /* a slice per frame: the cursor keeps its place */
        const BYTE *t = datapad_item(pos);
        if (!t) continue;
        const BYTE *owner = *(const BYTE * const *)(t + 0x38);
        if (!dp_readable(owner, 0x70)) continue;
        const BYTE *up = *(const BYTE * const *)(owner + 0x38);
        if (!up) continue;
        const char *on = datapad_entity_name(owner);
        if (!strcmp(on, "FilterLabel") && up == clone) { if (!strcmp(datapad_rtti(t), ".?AVTtGuiText@@")) datapad_label_text[k] = t; }
        else if (!strcmp(on, "Label") && dp_readable(up, 0x70) && !strcmp(datapad_entity_name(up), "DP_FliterTally") &&
                 *(const BYTE * const *)(up + 0x38) == clone) { if (!strcmp(datapad_rtti(t), ".?AVTtGuiText@@")) datapad_tally_ref[k] = t; }
    }
    dp_fast_end();
    datapad_resolve_pos[k] = pos;
    /* reached the end of the registry without both texts: the mark was wrong (registry rebuilt), search everything once */
    if (pos >= datapad_registry_count && !(datapad_label_text[k] && datapad_tally_ref[k]) && !datapad_resolve_full[k]) { datapad_resolve_full[k] = 1; datapad_resolve_pos[k] = 0; }
}
static void datapad_apply_texts(void) {
    for (int k = 0; k < datapad_set_count; k++) {
        const BYTE *clone = datapad_sets[k].clone;
        if (!dp_readable(clone, 0x70)) continue;
        int stale = !datapad_label_text[k] || !datapad_tally_ref[k] || !dp_readable(datapad_label_text[k], 0x100) || !dp_readable(datapad_tally_ref[k], 0x100) ||
                    strcmp(datapad_rtti(datapad_label_text[k]), ".?AVTtGuiText@@") || strcmp(datapad_rtti(datapad_tally_ref[k]), ".?AVTtGuiText@@") ||
                    !dp_readable(*(const BYTE * const *)(datapad_label_text[k] + 0x38), 0x70) ||
                    *(const BYTE * const *)(*(const BYTE * const *)(datapad_label_text[k] + 0x38) + 0x38) != clone;
        /* Diagnosis (2026-12-20: the button showed "Extra" at every opening): one line per change of state, not per frame. */
        static int last_state[4] = {-1, -1, -1, -1};
        static const BYTE *last_text[4];
        if (stale) datapad_resolve_texts(k);   /* one slice per frame until both texts are found */
        if (datapad_label_text[k] && dp_readable(datapad_label_text[k], 0x100)) {
            BYTE *t = (BYTE *)datapad_label_text[k];
            const char *now = *(const char * volatile *)(t + 0xe0);
            int state = (stale ? 1 : 0) | (now == datapad_label_string ? 0 : 2);
            if (state != last_state[k] || last_text[k] != t) {
                char v[160];
                snprintf(v, sizeof v, "label set %d: stale=%d, game had '%.20s' (%p), component %p", k, stale, dp_readable(now, 4) ? now : "?", (const void *)now, (const void *)t);
                say(v, 0);
                last_state[k] = state; last_text[k] = t;
            }
            if (now != datapad_label_string) *(const char * volatile *)(t + 0xe0) = datapad_label_string;
        } else if (last_state[k] != 9) { last_state[k] = 9; say("datapad: label component not found yet", (unsigned)k); }
        /* The count is computed by the button's own tally component from filters that count the "Extra" characters (26/78 on the clone, which is wrong for
         * it), and it rewrites its text whenever it recounts: the badge is hidden on the new button instead of showing another button's number. */
        if (datapad_tally_ref[k] && dp_readable(datapad_tally_ref[k], 0x100)) {
            const BYTE *owner = *(const BYTE * const *)(datapad_tally_ref[k] + 0x38);
            const BYTE *badge = dp_readable(owner, 0x70) ? *(const BYTE * const *)(owner + 0x38) : NULL;   /* the "DP_FliterTally" entity */
            if (badge && datapad_hidden[k] != badge) { datapad_disable((void *)badge); datapad_hidden[k] = badge; say("datapad: count badge hidden", (unsigned)k); }
        }
    }
}

/* Class index shown by the grid: the clone is class 10, ALL is class 11 (the game has 11 classes). The game keeps the selected index in a
 * blackboard int at (**(grid+0x220))+0xe8; its notification is FUN_1411021d0(variable). */
static void datapad_remap(int notify) {
    BYTE *exe = (BYTE *)GetModuleHandleA(NULL);
    if (!datapad_set_count || !datapad_grid_live() || !datapad_find_component) return;
    const BYTE *g = datapad_grid;
    const BYTE *holder = dp_readable(g + 0x220, 8) ? *(const BYTE * const *)(g + 0x220) : NULL;
    BYTE *obj = holder && dp_readable(holder, 8) ? *(BYTE * const *)holder : NULL;
    if (!obj || !dp_readable(obj + 0xe8, 4)) return;
    volatile int *slot = (volatile int *)(obj + 0xe8);
    for (int k = 0; k < datapad_set_count; k++) {
        const BYTE *parent = datapad_sets[k].parent, *clone = datapad_sets[k].clone;
        if (!dp_readable(parent, 0x70) || !dp_readable(clone, 0x70) || *(const BYTE * const *)(clone + 0x38) != parent ||
            strcmp(datapad_entity_name(clone), "CharacterClassFilter_10")) continue;   /* a scene that was unloaded */
        DatapadString nm;
        if (!datapad_string(&nm, "TtGuiHighlight")) continue;
        void *comp = datapad_find_component((void *)parent, &nm);
        const BYTE *hl = comp ? ((const BYTE *(*)(void *))(void *)(exe + DATAPAD_GET_HIGHLIGHTED_RVA))(comp) : NULL;
        if (!hl) continue;
        int want = -1;
        if (hl == clone) want = datapad_class_index;
        else if (!strcmp(datapad_entity_name(hl), "CharacterClassFilter10")) want = datapad_class_index + 1;
        if (want < 0 || *slot == want) continue;
        *slot = want;
        if (notify) ((void (*)(void *))(void *)(exe + DATAPAD_NOTIFY_RVA))(obj - 0x40);
    }
}
static BYTE *datapad_collection_of_grid(void *grid);
static void datapad_apply_texts(void);
static void datapad_gridact_detour(void *grid);
static void datapad_rebuild_lists(BYTE *exe, BYTE *collection);
static int datapad_ensure_rows(BYTE *exe, BYTE *collection);
/* Watches the character folder (subfolders too): a file added or removed while the game runs, also with the Datapad open, shows up without reopening. */
static HANDLE datapad_watch = INVALID_HANDLE_VALUE;
static ULONGLONG datapad_watch_due;
static void datapad_watch_tick(void) {
    if (datapad_watch == INVALID_HANDLE_VALUE) {
        datapad_watch = FindFirstChangeNotificationA(ROOT, TRUE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE);
        if (datapad_watch == INVALID_HANDLE_VALUE) datapad_watch = NULL;   /* no folder yet: not retried every frame */
    }
    if (!datapad_watch) return;
    if (WaitForSingleObject(datapad_watch, 0) == WAIT_OBJECT_0) {
        FindNextChangeNotification(datapad_watch);
        datapad_watch_due = GetTickCount64() + 700;   /* a copy writes several times: wait until it settles */
    }
    if (datapad_watch_due && GetTickCount64() >= datapad_watch_due && datapad_grid) {
        datapad_watch_due = 0;
        BYTE *exe = (BYTE *)GetModuleHandleA(NULL), *collection = datapad_collection_of_grid(datapad_grid);
        if (collection && datapad_ensure_rows(exe, collection)) datapad_rebuild_lists(exe, collection);
    }
}
static void datapad_tick(void) {
    datapad_grid_live();
    /* No character file: no button is made, so the registry is not walked at all (nothing to find it for). */
    if (datapad_live_files()) datapad_scan_slice(DATAPAD_SLICE_MS);
    if (datapad_n9) {
        static int logged;
        if (!logged) { logged = 1; say("datapad: Extra buttons found by the sliced scan, registry", (unsigned)datapad_registry_count); }
        datapad_sync_buttons();
    }
    datapad_apply_texts();
    { BYTE *collection = datapad_grid ? datapad_collection_of_grid(datapad_grid) : NULL; if (collection && dp_readable(collection + 400, 8)) datapad_apply_state(*(BYTE **)(collection + 400)); }
    datapad_remap(1);
    datapad_watch_tick();
    if (datapad_on_game_thread) datapad_on_game_thread(datapad_tick);  /* re-queued from inside: the hook keeps the entry, so it runs every frame */
}
/* Starts the per-frame tick (once) as soon as the ScriptHook is there: called from the list builder, which runs while the game loads. */
static void datapad_start_tick(void) {
    if (datapad_tick_on || !datapad_bind_hook()) return;
    if (!InterlockedExchange(&datapad_tick_on, 1)) datapad_on_game_thread(datapad_tick);
}

/* ---- the lists ---- */
/* Our rows are in the list of "Extra" (their CharacterClass is a Civilian object): take them out, and put them in the new category's list. */
static void datapad_fix_lists(BYTE *exe, BYTE *collection) {
    BYTE *classes = *(BYTE **)(collection + 0x198), *characters = *(BYTE **)(collection + 400);
    if (!dp_readable(classes, 0x150) || !dp_readable(characters, 0x150)) return;
    int idx = dp_row(classes, DATAPAD_CLASS_NAME);
    long lists = (*(long long *)(collection + 0x1a8) - *(long long *)(collection + 0x1a0)) / 0x18;
    if (idx < 0 || idx >= lists || memcmp(exe + DATAPAD_MAKE_REF_RVA, datapad_make_ref_head, sizeof datapad_make_ref_head) ||
        memcmp(exe + DATAPAD_LIST_ADD_RVA, datapad_list_add_head, sizeof datapad_list_add_head) ||
        memcmp(exe + DATAPAD_RELEASE_RVA, datapad_release_head, sizeof datapad_release_head)) return;
    datapad_class_index = idx;
    int mine[DATAPAD_MAX], nmine = 0, shown[DATAPAD_MAX], nshown = 0;
    for (int i = 0; i < datapad_file_count && nmine < DATAPAD_MAX; i++) if (datapad_files[i].row >= 0) { mine[nmine++] = datapad_files[i].row; if (!datapad_files[i].gone) shown[nshown++] = datapad_files[i].row; }
    for (long l = 0; l < lists; l++) {
        if (l == idx) continue;
        BYTE *list = *(BYTE **)(collection + 0x1a0) + (size_t)l * 0x18, *b = *(BYTE **)list, *e = *(BYTE **)(list + 8), *w = b;
        for (BYTE *p = b; p < e; p += 16) {
            uint32_t row = *(const uint32_t *)(p + 8);
            int ours = 0;
            for (int k = 0; k < nmine && !ours; k++) ours = (uint32_t)mine[k] == row;
            if (ours) { ((void (*)(void *, void *))(void *)(exe + DATAPAD_RELEASE_RVA))(p, NULL); continue; }
            if (w != p) memcpy(w, p, 16);
            w += 16;
        }
        *(BYTE **)(list + 8) = w;
    }
    BYTE *list = *(BYTE **)(collection + 0x1a0) + (size_t)idx * 0x18;
    if (*(BYTE **)list != *(BYTE **)(list + 8)) return;   /* already filled */
    for (int k = 0; k < nshown; k++) {
        BYTE ref[32] = {0};
        ((void *(*)(void *, void *, int))(void *)(exe + DATAPAD_MAKE_REF_RVA))(ref, characters, shown[k]);
        ((void *(*)(void *, void *))(void *)(exe + DATAPAD_LIST_ADD_RVA))(list, ref);
        ((void (*)(void *, void *))(void *)(exe + DATAPAD_RELEASE_RVA))(ref, NULL);
    }
}

/* The category itself is a row of the CharacterClasses table, added with the game's own AddEntry before the lists are built. */
static void datapad_ensure_class(BYTE *exe, BYTE *collection) {
    static const BYTE zero_guid[16];
    BYTE *classes = dp_readable(collection + 0x198, 8) ? *(BYTE **)(collection + 0x198) : NULL;
    if (!classes || !dp_readable(classes, 0x150) || dp_row(classes, DATAPAD_CLASS_NAME) >= 0) return;
    if (memcmp(exe + DATAPAD_ADD_ENTRY_RVA, datapad_add_entry_head, sizeof datapad_add_entry_head)) return;
    ((datapad_add_entry_fn)(void *)(exe + DATAPAD_ADD_ENTRY_RVA))(classes, DATAPAD_CLASS_NAME, zero_guid);
    say("datapad: category row added", (unsigned)dp_rows(classes));
}

/* ---- hooks ---- */
static BYTE *datapad_collection_of_grid(void *grid) {
    const BYTE *g = grid;
    if (!dp_readable(g + 0xd0, 8)) return NULL;
    BYTE *c = (BYTE *)(*(const uintptr_t *)(g + 0xd0) & ~(uintptr_t)1);
    return dp_readable(c + 0x190, 0x20) ? c : NULL;
}

static void datapad_builder_detour(void *collection) {
    BYTE *exe = (BYTE *)GetModuleHandleA(NULL);
    datapad_start_tick();
    double t = dp_now();
    if (collection) { datapad_ensure_class(exe, collection); datapad_ensure_rows(exe, collection); }
    dp_lap("datapad: time builder rows", &t);
    datapad_builder_original(collection);
    dp_lap("datapad: time builder game", &t);
    if (collection) datapad_fix_lists(exe, collection);
    dp_lap("datapad: time builder lists", &t);
}

/* Asks the game to rebuild the class lists the way it does when the Characters table changes. */
static void datapad_rebuild_lists(BYTE *exe, BYTE *collection) {
    if (memcmp(exe + DATAPAD_CHANGED_RVA, datapad_changed_head, sizeof datapad_changed_head)) return;
    uint64_t entry[4] = {*(uint64_t *)(collection + 400), 0, 0, 0};
    uint64_t changes[2] = {(uint64_t)(uintptr_t)entry, (uint64_t)(uintptr_t)(entry + 4)};
    ((void (*)(void *, void *))(void *)(exe + DATAPAD_CHANGED_RVA))(collection, changes);
}

/* [DATAPAD] Diagnostics=1: logs how the first custom row differs from its template row (KitFisto), column by column, each time the grid opens. */
static void datapad_diag(BYTE *collection) {
    static int times;
    if (times++ > 3 || GetPrivateProfileIntA("DATAPAD", "Diagnostics", 0, DATAPAD_INI) != 1) return;
    BYTE *characters = dp_readable(collection + 400, 8) ? *(BYTE **)(collection + 400) : NULL;
    if (!characters || !datapad_file_count || datapad_files[0].row < 0) return;
    int kit = dp_row(characters, "KitFisto"), mine = datapad_files[0].row, st = dp_col(characters, "Collect State");
    const BYTE *cols = *(const BYTE * const *)(characters + 0x30), *cols_end = *(const BYTE * const *)(characters + 0x38);
    long ncols = (cols_end - cols) / 0x48;
    char line[600];
    size_t n = (size_t)snprintf(line, sizeof line, "row %d vs KitFisto %d, Collect State col %d: ", mine, kit, st);
    for (long c = 0; c < ncols && n + 40 < sizeof line; c++) {
        const BYTE *a = dp_obj(characters, mine, (int)c), *b = dp_obj(characters, kit, (int)c);
        if (!a || !b) { n += (size_t)snprintf(line + n, sizeof line - n, "[%ld none]", c); continue; }
        if (a == b) continue;
        n += (size_t)snprintf(line + n, sizeof line - n, "[%ld %08x/%08x]", c, *(const unsigned *)(a + 0x18), *(const unsigned *)(b + 0x18));
    }
    say_text("datapad: diag", line);
    if (st >= 0) {
        const BYTE *a = dp_obj(characters, mine, st), *b = dp_obj(characters, kit, st);
        char v[120];
        snprintf(v, sizeof v, "Collect State: custom=%u (obj %p) KitFisto=%u (obj %p) Anakin_Padawan row=%d", a ? *(const unsigned *)(a + 0x18) : 99, (const void *)a,
                 b ? *(const unsigned *)(b + 0x18) : 99, (const void *)b, dp_row(characters, "Anakin_Padawan"));
        say_text("datapad: diag", v);
    }
}

static void datapad_gridact_detour(void *grid) {
    BYTE *exe = (BYTE *)GetModuleHandleA(NULL), *collection = datapad_collection_of_grid(grid);
    datapad_set_grid(grid);
    double t = dp_now(), t_all = t;
    if (collection && datapad_ensure_rows(exe, collection)) datapad_rebuild_lists(exe, collection);
    dp_lap("datapad: time rows+lists", &t);
    datapad_gridact_original(grid);
    dp_lap("datapad: time game activation", &t);
    if (collection && dp_readable(collection + 400, 8)) datapad_apply_state(*(BYTE **)(collection + 400));
    if (collection) datapad_diag(collection);
    datapad_sync_buttons();
    dp_lap("datapad: time buttons", &t);
    if (dp_timing()) { char v[96]; snprintf(v, sizeof v, "%.2f ms, registry %d", dp_now() - t_all, datapad_registry_count); say_text("datapad: time activation total", v); }
    datapad_start_tick();
}

static void datapad_selcat_detour(void *grid) {
    datapad_set_grid(grid);
    { BYTE *collection = datapad_collection_of_grid(grid); if (collection && dp_readable(collection + 400, 8)) datapad_apply_state(*(BYTE **)(collection + 400)); }
    datapad_remap(0);
    datapad_selcat_original(grid);
}

/* The customizer sleeps in fixed steps while it loads a character (IAT slot of Sleep at DLL+0x2c018; offsets are those of the pinned DLL build):
 *   +0x13921  Sleep(3000)  after the identity change, before it takes the new player's "nttRenderTTExportObject" (model +0x1b0, material +0x258)
 *   +0xc8b4   Sleep(100)   in a loop that re-checks a resource until it is loaded
 *   +0xc56e   Sleep(2000)  the on-screen message stays 2 s, after everything was applied
 * [DATAPAD] FastLoad=1 (default): the first waits until that component has its model and material (3000 ms stays the limit), the second polls every 15 ms,
 * the third lets a new click through at once. Timing=1 logs each wait of the load. */
#define DATAPAD_SLEEP_IDENTITY 0x13921
#define DATAPAD_SLEEP_RESOURCE 0xc8b4
#define DATAPAD_SLEEP_MESSAGE 0xc56e
static VOID (WINAPI *datapad_real_sleep)(DWORD);
static volatile LONG datapad_sleep_log;
static volatile LONG datapad_poll_ms, datapad_poll_n;
static int datapad_fastload;
static void *(*datapad_get_player)(void);

/* [DATAPAD] LoadTrace=1 (research, read-only): after the identity change, samples the new player's render component (0x300 bytes) and its model object
 * (0x200 bytes) every 10 ms for 2 s and logs every 8-byte word that changed, to find the field that says "the model is loaded" and replace the fixed settle. */
static void datapad_trace_model(void) {
    static BYTE prev_c[0x300], prev_m[0x200];
    double t0 = dp_now();
    int lines = 0, have = 0;
    void *last_comp = NULL;
    while (dp_now() - t0 < 2000.0 && lines < 160) {
        datapad_real_sleep(10);
        void *player = datapad_get_player ? datapad_get_player() : NULL;
        DatapadString nm;
        if (!player || !datapad_string(&nm, "nttRenderTTExportObject")) continue;
        const BYTE *comp = datapad_find_component(player, &nm);
        if (!comp || !dp_readable(comp, 0x300)) continue;
        const BYTE *model = *(const BYTE * const *)(comp + 0x1b0);
        BYTE cur_c[0x300], cur_m[0x200] = {0};
        memcpy(cur_c, comp, sizeof cur_c);
        int has_m = model && dp_readable(model, sizeof cur_m);
        if (has_m) memcpy(cur_m, model, sizeof cur_m);
        double ms = dp_now() - t0;
        char v[200];
        if (comp != last_comp) { snprintf(v, sizeof v, "t=%.0f component %p model %p", ms, (const void *)comp, (const void *)model); say_text("datapad: trace", v); last_comp = (void *)comp; have = 0; lines++; }
        if (have) {
            for (int o = 0; o < 0x300 && lines < 160; o += 8) if (memcmp(cur_c + o, prev_c + o, 8)) {
                snprintf(v, sizeof v, "t=%.0f comp+%#x %016llx -> %016llx", ms, o, *(unsigned long long *)(prev_c + o), *(unsigned long long *)(cur_c + o));
                say_text("datapad: trace", v); lines++;
            }
            if (has_m) for (int o = 0; o < 0x200 && lines < 160; o += 8) if (memcmp(cur_m + o, prev_m + o, 8)) {
                snprintf(v, sizeof v, "t=%.0f model+%#x %016llx -> %016llx", ms, o, *(unsigned long long *)(prev_m + o), *(unsigned long long *)(cur_m + o));
                say_text("datapad: trace", v); lines++;
            }
        }
        memcpy(prev_c, cur_c, sizeof prev_c); memcpy(prev_m, cur_m, sizeof prev_m); have = 1;
    }
}

/* Waits until the player's model has been REPLACED. Measured with LoadTrace: after the identity change the old nttRenderTTExportObject (still alive at 10 ms) is
 * torn down at 70-140 ms and a new one, with its own model object, appears at 80-180 ms and never changes after that (it is born ready). So the signal is
 * "the component is a different one than at the start and the same for two polls in a row", with model and material set. If it does not change in 600 ms
 * the model was not replaced (the same base character) and there is nothing to wait for. max_ms is only a guard against a hang. Returns the ms waited. */
/* The base prefab the file asks for (its first quoted string, without folders and extension), and the name of the player's entity. */
static char datapad_prev_name[96];   /* the player's entity name at the click, BEFORE the identity change (afterwards the entity is the new one) */
static int datapad_requested_prefab(char *out, size_t cap) {
    char text[512];
    FILE *in = fopen(last_path, "rb");
    if (!in) return 0;
    size_t n = fread(text, 1, sizeof text, in);
    fclose(in);
    return datapad_prefab_name(text, n, out, cap);
}
static double datapad_wait_model(DWORD max_ms) {
    double t0 = dp_now();
    char want[96];
    int known = datapad_requested_prefab(want, sizeof want);
    if (dp_timing()) {
        void *player = datapad_get_player ? datapad_get_player() : NULL;
        char v[260];
        snprintf(v, sizeof v, "file asks '%s', player before '%s', now '%s'", known ? want : "?", datapad_prev_name,
                 player && dp_readable(player, 0x70) ? datapad_entity_name(player) : "");
        say_text("datapad: prefab compare", v);
    }
    const BYTE *first = NULL, *last = NULL;
    int stable = 0, same = 0;
    const char *how = "guard";
    while (dp_now() - t0 < (double)max_ms) {
        datapad_real_sleep(10);
        void *player = datapad_get_player ? datapad_get_player() : NULL;
        DatapadString nm;
        if (!player || !datapad_find_component || !datapad_string(&nm, "nttRenderTTExportObject")) { stable = same = 0; continue; }
        const BYTE *comp = datapad_find_component(player, &nm);
        if (!comp || !dp_readable(comp, 0x260)) { stable = same = 0; last = NULL; continue; }
        if (!first) first = comp;
        if (comp != first) {
            same = 0;
            stable = (comp == last) ? stable + 1 : 0;
            if (stable >= 2 && *(const void * const *)(comp + 0x1b0) && *(const void * const *)(comp + 0x258)) { how = "replaced"; break; }
        } else {
            /* Measured: when the model is not going to be replaced the entity already carries the requested prefab's name; when it is, it shows the
             * transition name (chars/minifig/hologram/...) first. The same name and the same component for 3 polls in a row: nothing to wait for. */
            const char *have = dp_readable(player, 0x70) ? datapad_entity_name(player) : "";
            same = (known && !_stricmp(want, have)) ? same + 1 : 0;
            if (same >= 3) { how = "same prefab"; break; }
            if (dp_now() - t0 > 600.0) { how = "unchanged"; break; }
        }
        last = comp;
    }
    double ms = dp_now() - t0;
    if (dp_timing()) { char v[100]; snprintf(v, sizeof v, "model %s after %.0f ms", how, ms); say_text("datapad: model wait", v); }
    return ms;
}

static VOID WINAPI datapad_sleep_spy(DWORD ms) {
    size_t caller = (size_t)((BYTE *)__builtin_return_address(0) - (BYTE *)custom_base);
    double t = dp_now();
    int logged = datapad_sleep_log;
    if (datapad_fastload && datapad_sleep_log) {
        if (ms == 3000 && caller == DATAPAD_SLEEP_IDENTITY && datapad_get_player) {
            if (GetPrivateProfileIntA("DATAPAD", "LoadTrace", 0, DATAPAD_INI) == 1) { datapad_trace_model(); goto done; }
            datapad_wait_model(ms); goto done;
        }
        if (ms == 100 && caller == DATAPAD_SLEEP_RESOURCE) { datapad_real_sleep(15); goto done; }
        if (ms == 2000 && caller == DATAPAD_SLEEP_MESSAGE) InterlockedExchange(&datapad_busy, 0);
    }
    datapad_real_sleep(ms);
done:
    if (!logged) return;
    if (ms <= 20 || caller == DATAPAD_SLEEP_RESOURCE) { InterlockedAdd(&datapad_poll_ms, (LONG)(dp_now() - t + 0.5)); InterlockedIncrement(&datapad_poll_n); return; }
    if (!dp_timing()) return;
    char v[160];
    snprintf(v, sizeof v, "Sleep(%lu) took %.0f ms, caller DLL+%#llx", (unsigned long)ms, dp_now() - t, (unsigned long long)caller);
    say_text("datapad: load wait", v);
}
static void datapad_spy_install(void) {
    static int done;
    if (done || !custom_base) return;
    done = 1;
    datapad_fastload = GetPrivateProfileIntA("DATAPAD", "FastLoad", 1, DATAPAD_INI) == 1;
    if (!datapad_fastload && !dp_timing()) return;
    if (datapad_bind_hook()) datapad_get_player = (void *(*)(void))(void *)GetProcAddress((HMODULE)module_at("ScriptHookLSWSS.dll", HOOK_STAMP), "GetPlayerEntity");
    void **slot = (void **)((BYTE *)custom_base + 0x2c018);
    if (!dp_readable(slot, sizeof *slot)) return;
    if (*slot != (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "Sleep")) { say("datapad: Sleep slot not as expected", 0); return; }
    DWORD old;
    if (!VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old)) return;
    datapad_real_sleep = (VOID (WINAPI *)(DWORD))*slot;
    *slot = (void *)datapad_sleep_spy;
    VirtualProtect(slot, sizeof *slot, old, &old);
    say("datapad: load waits watched, fast load", (unsigned)datapad_fastload);
}

/* [DATAPAD] RestoreLast=1 (default): the last created character loaded from the Datapad is remembered in scripts/LSWSSPad.last (its path under
 * scripts/CharacterCustomizer, no ".dat") and loaded again when a new player entity has stayed put while the world runs (pad.c, lastchar_tick). Picking a
 * game character in the Datapad, or the creator giving the original character back, forgets it. */
#define DATAPAD_LAST ".\\scripts\\LSWSSPad.last"
static volatile LONG datapad_thread_live;
static volatile uintptr_t datapad_done_player;   /* the player entity right after the last Datapad load finished */
static void datapad_remember(const char *rel) {
    FILE *f = fopen(DATAPAD_LAST, "wb");
    if (!f) { say_text("datapad: cannot remember the character", rel); return; }
    fputs(rel, f);
    fclose(f);
}
static int datapad_recall(char *out, size_t cap) {
    FILE *f = fopen(DATAPAD_LAST, "rb");
    if (!f) return 0;
    size_t n = fread(out, 1, cap - 1, f);
    fclose(f);
    while (n && (out[n - 1] == '\n' || out[n - 1] == '\r' || out[n - 1] == ' ')) n--;
    out[n] = 0;
    return n > 0;
}
static void datapad_forget(void) {
    if (DeleteFileA(DATAPAD_LAST)) say("datapad: remembered character forgotten", 1);
}

static DWORD WINAPI datapad_thread(LPVOID arg) {
    char *rel = (char *)arg;
    char path[MAX_PATH];
    InterlockedIncrement(&datapad_thread_live);
    datapad_spy_install();
    datapad_prev_name[0] = 0;
    if (datapad_get_player) {
        void *player = datapad_get_player();
        if (player && dp_readable(player, 0x70)) snprintf(datapad_prev_name, sizeof datapad_prev_name, "%s", datapad_entity_name(player));
    }
    double load_t0 = dp_now();
    datapad_poll_ms = datapad_poll_n = 0;
    datapad_sleep_log = 1;
    if (snprintf(path, sizeof path, ROOT "%s.dat", rel) < (int)sizeof path) {
        snprintf(last_rel, sizeof last_rel, "%s", rel);
        snprintf(last_path, sizeof last_path, "%s", path);
        say_text("datapad: loading", rel);
        load_character(rel, path, 1, NULL);
        datapad_sleep_log = 0;
        if (dp_timing()) { char v[160]; snprintf(v, sizeof v, "%.0f ms total, short polls %ld ms in %ld sleeps", dp_now() - load_t0, (long)datapad_poll_ms, (long)datapad_poll_n); say_text("datapad: load time", v); }
        say("datapad: loaded", 1);
        datapad_remember(rel);
    }
    free(rel);
    datapad_done_player = datapad_get_player ? (uintptr_t)datapad_get_player() : 0;
    InterlockedDecrement(&datapad_thread_live);
    InterlockedExchange(&datapad_busy, 0);
    return 0;
}

static uint64_t datapad_load_detour(void *self, int player, void *a, void **b) {
    const char *name = NULL;
    if (b && !IsBadReadPtr(b, sizeof *b) && *b && !IsBadReadPtr(*b, sizeof DATAPAD_PREFIX)) name = (const char *)*b;
    if (name && custom_base && !strncmp(name, DATAPAD_PREFIX, sizeof DATAPAD_PREFIX - 1)) {
        char rel[MAX_PATH];
        size_t n = 0;
        while (n + 1 < sizeof rel && !IsBadReadPtr(name + 3 + n, 1) && name[3 + n]) { rel[n] = name[3 + n]; n++; }
        rel[n] = 0;
        char path[MAX_PATH];
        DWORD attr = INVALID_FILE_ATTRIBUTES;
        if (datapad_safe_rel(rel) && snprintf(path, sizeof path, ROOT "%s.dat", rel) < (int)sizeof path) attr = GetFileAttributesA(path);
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
            say_text("datapad: character file missing", rel);
            return 1; /* never fall through to the native swap of the donor character */
        }
        if (InterlockedExchange(&datapad_busy, 1)) return 1;
        char *copy = _strdup(rel);
        HANDLE t = copy ? CreateThread(NULL, 0, datapad_thread, copy, 0, NULL) : NULL;
        if (!t) { free(copy); InterlockedExchange(&datapad_busy, 0); return 1; }
        CloseHandle(t);
        return 1;
    }
    if (name && custom_base) datapad_forget();   /* a game character was picked on purpose */
    return datapad_load_original(self, player, a, b);
}

static int datapad_hook(BYTE *target, const BYTE *expect, size_t length, void *detour, void **original) {
    if (memcmp(target, expect, length)) return 0;
    if (MH_CreateHook(target, detour, original) != MH_OK) return 0;
    if (MH_EnableHook(target) != MH_OK) { MH_RemoveHook(target); return 0; }
    return 1;
}

/* Returns the number of hooks installed (4 when everything is on). Refuses, changing nothing, for another game build or other bytes. */
static int install_datapad(HMODULE exe) {
    if (GetPrivateProfileIntA("DATAPAD", "Enabled", 1, DATAPAD_INI) != 1) return 0;
    GetPrivateProfileStringA("DATAPAD", "DefaultDonor", "BattleDroid", datapad_donor_default, sizeof datapad_donor_default, DATAPAD_INI);
    if (stamp_of(exe) != DATAPAD_GAME_STAMP) { say("datapad: other game build", 0); return 0; }
    BYTE *base = (BYTE *)exe;
    if (memcmp(base + DATAPAD_BUILDER_RVA, datapad_builder_prologue, DATAPAD_PROLOGUE) ||
        memcmp(base + DATAPAD_GRIDACT_RVA, datapad_gridact_prologue, DATAPAD_PROLOGUE) ||
        memcmp(base + DATAPAD_LOAD_RVA, datapad_load_prologue, DATAPAD_PROLOGUE) ||
        memcmp(base + DATAPAD_SELCAT_RVA, datapad_selcat_prologue, DATAPAD_SELCAT_PROLOGUE) ||
        memcmp(base + DATAPAD_ADD_ENTRY_RVA, datapad_add_entry_head, sizeof datapad_add_entry_head) ||
        memcmp(base + DATAPAD_CHANGED_RVA, datapad_changed_head, sizeof datapad_changed_head) ||
        memcmp(base + DATAPAD_GET_HIGHLIGHTED_RVA, datapad_get_highlighted_head, sizeof datapad_get_highlighted_head) ||
        memcmp(base + DATAPAD_NOTIFY_RVA, datapad_notify_head, sizeof datapad_notify_head) ||
        memcmp(base + DATAPAD_MAKE_REF_RVA, datapad_make_ref_head, sizeof datapad_make_ref_head) ||
        memcmp(base + DATAPAD_LIST_ADD_RVA, datapad_list_add_head, sizeof datapad_list_add_head) ||
        memcmp(base + DATAPAD_RELEASE_RVA, datapad_release_head, sizeof datapad_release_head)) {
        say("datapad: unexpected bytes", 0);
        return 0;
    }
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return 0;
    int n = 0;
    n += datapad_hook(base + DATAPAD_BUILDER_RVA, datapad_builder_prologue, DATAPAD_PROLOGUE, datapad_builder_detour, (void **)&datapad_builder_original);
    n += datapad_hook(base + DATAPAD_GRIDACT_RVA, datapad_gridact_prologue, DATAPAD_PROLOGUE, datapad_gridact_detour, (void **)&datapad_gridact_original);
    n += datapad_hook(base + DATAPAD_SELCAT_RVA, datapad_selcat_prologue, DATAPAD_SELCAT_PROLOGUE, datapad_selcat_detour, (void **)&datapad_selcat_original);
    n += datapad_hook(base + DATAPAD_LOAD_RVA, datapad_load_prologue, DATAPAD_PROLOGUE, datapad_load_detour, (void **)&datapad_load_original);
    return n;
}
