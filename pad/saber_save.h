// Keep the native .dat byte-for-byte compatible. The sibling is optional.
static char *saber_colors[]={"Default","Blue","Green","Purple","Yellow","Red","White"};
static int editor_color;
static void (*on_character_loaded)(int color,int play,int expected);

static int color_path(char *out,const char *dat) {
    size_t n=strlen(dat);
    if (n<4 || n+2>=MAX_PATH || _stricmp(dat+n-4,".dat")) return 0;
    memcpy(out,dat,n-4);
    strcpy(out+n-4,".saber");
    return 1;
}
static int saved_color(const char *dat) {
    char path[MAX_PATH],buf[16];
    if (!color_path(path,dat)) return 0;
    DWORD attr=GetFileAttributesA(path);
    if (attr==INVALID_FILE_ATTRIBUTES || attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) return 0;
    FILE *f=fopen(path,"rb");
    if (!f) return 0;
    size_t n=fread(buf,1,sizeof buf,f);
    fclose(f);
    for (size_t i=1;i<ARRAYSIZE(saber_colors);i++)
        if (n==strlen(saber_colors[i]) && !memcmp(buf,saber_colors[i],n)) return (int)i;
    return 0;
}
static int publish_character(const char *temp,const char *dest) {
    char path[MAX_PATH];
    if (!color_path(path,dest)) {
        if (!editor_color) return MoveFileA(temp,dest);
        SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return 0;
    }
    if (GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES || GetFileAttributesA(dest)!=INVALID_FILE_ATTRIBUTES) {
        SetLastError(ERROR_FILE_EXISTS);
        return 0;
    }
    if (!editor_color) return MoveFileA(temp,dest);
    HANDLE file=CreateFileA(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if (file==INVALID_HANDLE_VALUE) return 0;
    DWORD n=0,len=(DWORD)strlen(saber_colors[editor_color]);
    int ok=WriteFile(file,saber_colors[editor_color],len,&n,NULL) && n==len;
    if (!CloseHandle(file)) ok=0;
    if (ok && MoveFileA(temp,dest)) return 1;
    DWORD error=ok?GetLastError():ERROR_WRITE_FAULT;
    DeleteFileA(path);
    SetLastError(error);
    return 0;
}

static int blade_count(const char *path) {
    static const char *const files[]={"asajjventress","ashokatano","darthmaul",
        "quigonjinn","obiwan_padawan","macewindu","rey_ep9_orangesaber","darthvader_20th",
        "dooku","kyloren","moffgideon"};
    const char *file=strrchr(path,'/');
    if (!file) return 0;
    file++;
    for (size_t i=0;i<ARRAYSIZE(files);i++) {
        size_t n=strlen(files[i]);
        if (!_strnicmp(file,files[i],n) && !_stricmp(file+n,".prefab_baked")) return i<3?2:1;
    }
    return 0;
}

// The first quoted field of a native character record is its base prefab.
static int saved_blades(const char *dat) {
    FILE *f=fopen(dat,"rb");
    if (!f) return 0;
    char field[MAX_PATH];
    size_t n=fread(field,1,sizeof field,f);
    fclose(f);
    if (n<3 || field[0]!='"') return 0;
    char *end=memchr(field+1,'"',n-1);
    if (!end) return 0;
    *end=0;
    return blade_count(field+1);
}
