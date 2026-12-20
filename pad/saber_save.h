// Keep the native .dat byte-for-byte compatible. The sibling is optional.
static char *saber_colors[]={"Default","Blue","Green","Purple","Yellow","Red","White"};
typedef struct { int left,right; } SaberColors;
static SaberColors editor_color;
static int colored(SaberColors c) { return c.left || c.right; }
static SaberColors shared_color(int c) { return (SaberColors){c,c}; }
static void (*on_character_loaded)(SaberColors color,int play,int expected);

static int color_path(char *out,const char *dat) {
    size_t n=strlen(dat);
    if (n<4 || n+2>=MAX_PATH || _stricmp(dat+n-4,".dat")) return 0;
    memcpy(out,dat,n-4);
    strcpy(out+n-4,".saber");
    return 1;
}
static int parse_color(const char *buf,size_t n) {
    for (size_t i=0;i<ARRAYSIZE(saber_colors);i++)
        if (n==strlen(saber_colors[i]) && !memcmp(buf,saber_colors[i],n)) return (int)i;
    return -1;
}
static SaberColors saved_color(const char *dat) {
    char path[MAX_PATH],buf[16];
    if (!color_path(path,dat)) return shared_color(0);
    DWORD attr=GetFileAttributesA(path);
    if (attr==INVALID_FILE_ATTRIBUTES || attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) return shared_color(0);
    FILE *f=fopen(path,"rb");
    if (!f) return shared_color(0);
    size_t n=fread(buf,1,sizeof buf,f);
    int valid=feof(f) && !ferror(f);
    fclose(f);
    if (!valid) return shared_color(0);
    const char *sep=memchr(buf,',',n);
    int left=parse_color(buf,sep?(size_t)(sep-buf):n);
    int right=sep?parse_color(sep+1,n-(sep+1-buf)):left;
    if (left<0 || right<0) return shared_color(0);
    return (SaberColors){left,right};
}
static int publish_character(const char *temp,const char *dest) {
    char path[MAX_PATH];
    if (!color_path(path,dest)) {
        if (!colored(editor_color)) return MoveFileA(temp,dest);
        SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return 0;
    }
    if (GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES || GetFileAttributesA(dest)!=INVALID_FILE_ATTRIBUTES) {
        SetLastError(ERROR_FILE_EXISTS);
        return 0;
    }
    if (!colored(editor_color)) return MoveFileA(temp,dest);
    HANDLE file=CreateFileA(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if (file==INVALID_HANDLE_VALUE) return 0;
    const char *left=saber_colors[editor_color.left],*right=saber_colors[editor_color.right];
    char buf[16];
    int split=editor_color.left!=editor_color.right;
    int len=snprintf(buf,sizeof buf,"%s%s%s",left,split?",":"",split?right:"");
    DWORD n=0;
    int ok=len>0 && (size_t)len<sizeof buf && WriteFile(file,buf,len,&n,NULL) && n==(DWORD)len;
    if (!CloseHandle(file)) ok=0;
    if (ok && MoveFileA(temp,dest)) return 1;
    DWORD error=ok?GetLastError():ERROR_WRITE_FAULT;
    DeleteFileA(path);
    SetLastError(error);
    return 0;
}

static int class_blades(const char *path,int split) {
    static const char *const files[]={"asajjventress","ashokatano","darthmaul",
        "quigonjinn","obiwan_padawan","macewindu","rey_ep9_orangesaber","darthvader_20th",
        "dooku","kyloren","moffgideon",
        /* single-blade classes added by AClassExtras (mods/class-extras/classes.py): every class with a lightsaber gets the Saber Color menu */
        "anakin_jediknight","luke_endor","rey_ep9_5c","palpatine_black","darthsidious","rey_dark_ep9",
        "rey_ep7_lightsabre","finn_ep7_lightsabre"};
    const char *file=strrchr(path,'/');
    if (!file) return 0;
    file++;
    for (size_t i=0;i<ARRAYSIZE(files);i++) {
        size_t n=strlen(files[i]);
        if (!_strnicmp(file,files[i],n) && !_stricmp(file+n,".prefab_baked")) return split && i>=2?0:(i<3?2:1);
    }
    return 0;
}

static int blade_count(const char *path) { return class_blades(path,0); }

// The first quoted field of a native character record is its base prefab.
static int saved_blades(const char *dat,int split) {
    FILE *f=fopen(dat,"rb");
    if (!f) return 0;
    char field[MAX_PATH];
    size_t n=fread(field,1,sizeof field,f);
    fclose(f);
    if (n<3 || field[0]!='"') return 0;
    char *end=memchr(field+1,'"',n-1);
    if (!end) return 0;
    *end=0;
    return class_blades(field+1,split);
}
