#include <MinHook.h>
#include "saber_save.h"
#include "voice_menu.h"
#ifndef VOICE_LOG /* the plugin logs to ScriptHookPad.log; standalone tests stay quiet */
#define VOICE_LOG(what,value) ((void)0)
#endif
/* CharacterCustomizer 1.0.1 x64. The native renderer reads these rows, and
 * its Back handler follows parent. Only the pad owns the folder pages. */
#define ROOT "scripts/CharacterCustomizer/"
typedef struct {
    union { char small[16]; char *ptr; };
    size_t len, cap;
} CCString;
typedef struct { CCString label; void (*select)(void); } CCRow;
typedef struct CCMenu {
    uint64_t reserved;
    CCString title;
    int index, padding;
    CCRow *rows, *end, *limit;
    int top, bottom;
    struct CCMenu *parent;
} CCMenu;
_Static_assert(sizeof(CCRow)==40 && sizeof(CCMenu)==88, "Customizer x64 menu layout");

typedef struct Page {
    CCMenu menu;
    struct Page *child;
    char heading[MAX_PATH];
    int width;
    char dir[MAX_PATH]; /* root-relative, including trailing slash */
} Page;
static BYTE *custom_base;
static char save_dir[MAX_PATH];
static Page *roots[2];

static char *chars(CCString *s) { return s->cap < 16 ? s->small : s->ptr; }
static CCString view(char *name) {
    CCString s = {.len=strlen(name), .cap=15};
    if (s.len < 16) strcpy(s.small, name);
    else { s.ptr=name; s.cap=s.len; }
    return s;
}

static void discard(Page *p) {
    while (p) {
        Page *next = p->child;
        for (CCRow *r=p->menu.rows; r!=p->menu.end; ++r)
            if (r->label.cap >= 16) free(r->label.ptr);
        free(p->menu.rows);
        free(p);
        p=next;
    }
}

static int is_folder(const char *path) {
    DWORD a=GetFileAttributesA(path);
    return a!=INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) && !(a & FILE_ATTRIBUTE_REPARSE_POINT);
}

/* Recheck every component on use, including after a menu has been open. */
static int directory(char *path, const char *dir) {
    if (!*dir) CreateDirectoryA("scripts/CharacterCustomizer",NULL);
    if (snprintf(path,MAX_PATH,ROOT "%s",dir)>=MAX_PATH) return 0;
    for (char *p=path+sizeof(ROOT)-2; *p; ++p) {
        if (*p!='/') continue;
        *p=0;
        int ok=is_folder(path);
        *p='/';
        if (!ok) return 0;
    }
    return 1;
}

static void choose_creator(void);
static void choose_play(void);
static int compare_rows(const void *a, const void *b) {
    CCRow *x=(CCRow *)a, *y=(CCRow *)b;
    return _stricmp(chars(&x->label),chars(&y->label));
}

/* Measure once per folder, at the native 1080p title scale. Keep paths intact
 * for loading/saving even when the display name needs an ellipsis. */
static void measure_heading(Page *p) {
    strcpy(p->heading,p->dir);
    const char *path="ScriptHookLSWSS.otf";
    int registered=AddFontResourceExA(path,FR_PRIVATE,NULL);
    HDC dc=CreateCompatibleDC(NULL);
    HFONT font=CreateFontA(-26,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,
                           DEFAULT_PITCH,"News Gothic");
    HGDIOBJ old=dc && font ? SelectObject(dc,font) : NULL;
    SIZE size;
    int fit=0, n=(int)strlen(p->heading);
    p->width=480;
    if (old && GetTextExtentExPointA(dc,p->heading,n,418,&fit,NULL,&size)) {
        if (fit<n) {
            if (fit>MAX_PATH-4) fit=MAX_PATH-4;
            strcpy(p->heading+fit,"...");
        } else if (size.cx+40<480) p->width=size.cx+40;
    }
    if (old) SelectObject(dc,old);
    if (font) DeleteObject(font);
    if (dc) DeleteDC(dc);
    if (registered) RemoveFontResourceExA(path,FR_PRIVATE,NULL);
}
static Page *read_page(const char *dir, int play) {
    char pattern[MAX_PATH];
    if (!directory(pattern,dir) || strlen(pattern)+2>MAX_PATH) return NULL;
    strcat(pattern,"*");
    Page *p=calloc(1,sizeof *p);
    if (!p) return NULL;
    strcpy(p->dir,dir);
    CCMenu *m=&p->menu;
    if (*dir && play) measure_heading(p);
    m->title=view(!*dir ? "Characters" : play ? p->heading : p->dir);
    WIN32_FIND_DATAA f;
    HANDLE h=FindFirstFileA(pattern,&f);
    size_t n=0, capacity=0;
    if (h!=INVALID_HANDLE_VALUE) {
        do {
            char label[MAX_PATH+2];
            char *name=f.cFileName;
            if ((f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
                !strcmp(name,".") || !strcmp(name,"..") ||
                strlen(pattern)+strlen(name)>MAX_PATH) continue;
            if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                snprintf(label,sizeof label,"%s/",name);
            else {
                char *dot=strrchr(name,'.');
                if (!dot || dot==name || _stricmp(dot,".dat")) continue;
                *dot=0;
                strcpy(label,name);
            }
            if (n==capacity) {
                capacity=capacity ? capacity*2 : 16;
                CCRow *rows=realloc(m->rows,capacity*sizeof *rows);
                if (!rows) break;
                m->rows=rows;
                m->end=rows+n;
            }
            CCString s=view(label);
            if (s.cap>=16 && !(s.ptr=_strdup(label))) break;
            m->rows[n++]=(CCRow){s,play ? choose_play : choose_creator};
            m->end=m->rows+n;
        } while (FindNextFileA(h,&f));
        FindClose(h);
    }
    if (!n) {
        m->rows=calloc(1,sizeof(CCRow));
        if (!m->rows) { discard(p); return NULL; }
        m->rows->label=view("(Empty)");
        m->end=m->rows+(++n);
    }
    qsort(m->rows,n,sizeof(CCRow),compare_rows);
    m->limit=m->end;
    m->bottom=n>10 ? 10 : (int)n;
    return p;
}

static CCMenu **current(int play) {
    return (CCMenu **)(custom_base+(play ? 0x364c0 : 0x36340));
}
static void show(Page *p, int play) {
    p->menu.parent=*current(play);
    *current(play)=&p->menu;
    ((void (*)(void *))(custom_base+(play ? 0x58c0 : 0xb880)))(custom_base+(play ? 0x36480 : 0x36300));
}
static void browse(int play) {
    Page *p=read_page("",play);
    if (!p) return;
    discard(roots[play]);
    roots[play]=p;
    show(p,play);
}
static void open_creator(void) { browse(0); }
static void open_play(void) { browse(1); }

/* Loads a character file through the customizer's own callbacks and applies what the pad keeps beside it.
 * rel is the path under scripts/CharacterCustomizer without ".dat", path the file. Also used to put a
 * loaded character back after the creator was left without a selection. */
static char last_rel[MAX_PATH], last_path[MAX_PATH];
static void load_character(char *rel,const char *path,int play,const char *dir) {
    /* Both original callbacks copy the selected string from their static
     * menu before loading. Preserve the free-play fade and spawn sequence. */
    CCMenu *native=(CCMenu *)(custom_base+(play ? 0x35200 : 0x350b0));
    CCRow row={view(rel),NULL};
    CCRow *old=native->rows;
    int index=native->index;
    native->index=0;
    native->rows=&row;
    if (!play && dir) strcpy(save_dir,dir);
    ((void (*)(void))(custom_base+(play ? 0x195c0 : 0x18ae0)))();
    native->rows=old;
    native->index=index;
    SaberColors color=saved_color(path);
    int expected=colored(color)?saved_blades(path,color.left!=color.right):0;
    if (!expected) color=shared_color(0);
    if (!play) editor_color=color;
    Voice voice=voice_load(path);
    if (!play) editor_voice=voice;
    VOICE_LOG("voice of loaded character",(unsigned)voice.voice);
    voice_apply(voice);
    VOICE_LOG("voice rules written",(unsigned)voice.effect);
    name_apply(path);
    VOICE_LOG("subtitle name written",1);
    if (on_character_loaded) on_character_loaded(color,play,expected);
}

static void choose(int play) {
    Page *p=(Page *)*current(play);
    CCMenu *m=&p->menu;
    char rel[MAX_PATH], path[MAX_PATH];
    char *name=chars(&m->rows[m->index].label);
    if (snprintf(rel,sizeof rel,"%s%s",p->dir,name)>=MAX_PATH) return;
    if (rel[strlen(rel)-1]=='/') {
        Page *child=read_page(rel,play);
        if (!child) return;
        discard(p->child);
        p->child=child;
        show(child,play);
        return;
    }
    if (!directory(path,p->dir) || strlen(path)+strlen(name)+5>MAX_PATH) return;
    strcat(strcat(path,name),".dat");
    DWORD a=GetFileAttributesA(path);
    if (a==INVALID_FILE_ATTRIBUTES || (a & (FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))) return;
    snprintf(last_rel,sizeof last_rel,"%s",rel);
    snprintf(last_path,sizeof last_path,"%s",path);
    load_character(rel,path,play,p->dir);
}
static void choose_creator(void) { choose(0); }
static void choose_play(void) { choose(1); }

/* The original writer removes its target. Give it only a private scratch
 * name and publish the result with a non-replacing same-directory move. */
static int save_copy(const char *name, void (*writer)(const char *)) {
    char dir[MAX_PATH], temp[MAX_PATH], dest[MAX_PATH];
    if (strlen(name)+sizeof(ROOT)+strlen(save_dir)+4>MAX_PATH || !*name || strpbrk(name,"/\\:*?\"<>|") || !directory(dir,save_dir)) return 0;
    for (unsigned i=0;; ++i) {
        if (snprintf(temp,sizeof temp,"%s~cc-%lx-%x.dat",dir,GetCurrentProcessId(),i)>=MAX_PATH) return 0;
        HANDLE h=CreateFileA(temp,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
        if (h!=INVALID_HANDLE_VALUE) { CloseHandle(h); break; }
        if (GetLastError()!=ERROR_FILE_EXISTS) return 0;
    }
    temp[strlen(temp)-4]=0;
    writer(temp+sizeof(ROOT)-1);
    strcat(temp,".dat");
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (GetFileAttributesExA(temp,GetFileExInfoStandard,&data) && data.nFileSizeLow) {
        for (unsigned i=1;; ++i) {
            int len=snprintf(dest,sizeof dest,i==1 ? "%s%s.dat" : "%s%s (%u).dat",dir,name,i);
            if (len<0 || len>=MAX_PATH) break;
            if (publish_character(temp,dest)) {
                voice_save(dest,editor_voice);
                name_apply(dest); /* the saved name is now the character's name in subtitles */
                return 1;
            }
            DWORD err=GetLastError();
            if (err!=ERROR_ALREADY_EXISTS && err!=ERROR_FILE_EXISTS) break;
        }
    }
    DeleteFileA(temp);
    return 0;
}
static void (*native_writer)(CCString *);
static void write_native(const char *stem) {
    CCString src=view((char *)stem), owned;
    ((void (*)(CCString *,CCString *))(custom_base+0x2eb0))(&owned,&src);
    native_writer(&owned);
}
static void save_character(CCString *s) {
    int saved=save_copy(chars(s),write_native);
    /* The original writer consumes its by-value string, including on failure. */
    ((void (*)(CCString *))(custom_base+0x2dd0))(s);
    if (!saved)
        MessageBoxA(NULL,"Cannot save character. Check the name and folder.","Character Customizer",MB_ICONERROR);
}

static int install_folders(BYTE *base) {
    BYTE *creator=base+0x1d0d0, *play=base+0x1e190, *writer=base+0x165f0;
    if (memcmp(creator,"\x48\x83\xec\x28\xe8\xf7\xb0\xff\xff\x48\x8b\x05",12) ||
        memcmp(play,"\x48\x83\xec\x28\xe8\xc7\xa9\xff\xff\x48\x8b\x05",12) ||
        memcmp(writer,"\x48\x89\x5c\x24\x10\x48\x89\x74\x24\x18",10) ||
        memcmp(base+0x173d6,"\x48\x8b\xcb\xe8\xf2\xb9\xfe\xff",8)) return 0;
    MH_STATUS status=MH_Initialize();
    if (status!=MH_OK && status!=MH_ERROR_ALREADY_INITIALIZED) return 0;
    if (MH_CreateHook(creator,open_creator,NULL)!=MH_OK) return 0;
    if (MH_CreateHook(play,open_play,NULL)!=MH_OK) goto remove_creator;
    if (MH_CreateHook(writer,save_character,(void **)&native_writer)!=MH_OK) goto remove_play;
    custom_base=base;
    save_dir[0]=0;
    if (MH_QueueEnableHook(creator)==MH_OK && MH_QueueEnableHook(play)==MH_OK &&
        MH_QueueEnableHook(writer)==MH_OK && MH_ApplyQueued()==MH_OK) return 1;
    MH_RemoveHook(writer);
remove_play:
    MH_RemoveHook(play);
remove_creator:
    MH_RemoveHook(creator);
    return 0;
}
