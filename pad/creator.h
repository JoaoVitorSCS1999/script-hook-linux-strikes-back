/* Character Customization 1.0.1. See knowledge/mods.md for the verified layout. */
typedef struct { CCString name, prefab; } CharacterClass;
typedef struct { CharacterClass *first, *end, *limit; } ClassList;
_Static_assert(sizeof(CharacterClass)==64, "native class row size");

static int add_ventress(BYTE *base) {
    ClassList *classes=(ClassList *)(base+0x36520);
    /* The worker builds the visible menu before it starts polling input. */
    CCMenu *menu=(CCMenu *)(base+0x366e0);
    if (!menu->rows || menu->end!=menu->rows+20 || menu->limit<=menu->end ||
        menu->rows[19].select!=(void (*)(void))(base+0x1c990) ||
        memcmp(base+0x2497,"\xb9\x40\x05\x00\x00",5) ||
        memcmp(base+0x24b2,"\x48\x8d\x88\x40\x05\x00\x00",7) ||
        !classes->first || classes->end != classes->first+20 ||
        classes->limit != classes->end+1 ||
        *(CCMenu **)(base+0x36340) || *(CCMenu **)(base+0x364c0) ||
        strcmp(chars(&classes->first[19].prefab),"Chars/Minifig/DarthMaul/DarthMaul.prefab_baked"))
        return 0;
    DWORD attr=GetFileAttributesA("CP_CLONEWARS.DAT");
    if (attr==INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) return 0;
    CCString name=view("Dark Side (Asajj Ventress - Two Red Sabers)");
    CCString prefab=view("additionalcontent/cp_clonewars/chars/minifig/asajjventress/asajjventress.prefab_baked");
    /* Use the same owning copy constructor as the first 20 entries. */
    void (*copy)(CCString *,CCString *)=(void *)(base+0x2eb0);
    CharacterClass *slot=classes->end;
    copy(&slot->name,&name);
    copy(&slot->prefab,&prefab);
    copy(&menu->end->label,&name);
    menu->end->select=menu->rows[19].select;
    InterlockedExchangePointer((void *volatile *)&classes->end,slot+1);
    menu->end++;
    return 1;
}

/* Native Back follows the parent chain without applying either choice. */
static Page saber_page,right_page;

static CCRow saber_rows[ARRAYSIZE(saber_colors)];

static void (*native_class)(void);

static CharacterClass *selected_class(CCMenu *menu) {
    ClassList *list=(ClassList *)(custom_base+0x36520);
    if (menu!=(CCMenu *)(custom_base+0x366e0) || menu->index<0 ||
        menu->index>=list->end-list->first) return NULL;
    return list->first+menu->index;
}

/* "Voice" on the creator's first page, independent of the class: a voice, then the helmet effect. */
static Page voice_page,helmet_page;
static CCRow voice_rows[ARRAYSIZE(voice_labels)],helmet_rows[ARRAYSIZE(helmet_labels)];

static void apply_helmet(void) {
    CCMenu *page=*current(0);
    if (page!=&helmet_page.menu || (size_t)page->index>=ARRAYSIZE(helmet_labels) ||
        (size_t)voice_page.menu.index>=ARRAYSIZE(voice_labels)) return;
    editor_voice=(Voice){voice_page.menu.index,page->index};
    voice_apply(editor_voice);
    *current(0)=voice_page.menu.parent;
    ((void (*)(void *))(custom_base+0xb880))(custom_base+0x36300);
}
static void list_page(Page *p,CCRow *rows,char **labels,size_t count,char *title,void (*select)(void),int index) {
    for (size_t i=0;i<count;i++) rows[i]=(CCRow){view(labels[i]),select};
    p->menu=(CCMenu){.title=view(title),.rows=rows,.end=rows+count,.limit=rows+count,
        .index=index,.top=index>9?index-9:0,.bottom=index>9?index+1:(count>10?10:(int)count)};
    show(p,0);
}
static void choose_voice(void) {
    if (*current(0)!=&voice_page.menu) return;
    list_page(&helmet_page,helmet_rows,helmet_labels,ARRAYSIZE(helmet_labels),"Helmet Effect",
              apply_helmet,editor_voice.effect);
}
static void open_voice(void) {
    list_page(&voice_page,voice_rows,voice_labels,ARRAYSIZE(voice_labels),"Voice",
              choose_voice,editor_voice.voice);
}
/* Adds the row above "Exit Customizer", which must stay last (the pad relies on it). The vector
 * belongs to the customizer: grow it on the process heap, which its MSVC runtime frees from. */
static int add_voice_row(CCMenu *menu) {
    if (!menu || menu->parent || !menu->rows || menu->end<=menu->rows) return 0;
    size_t count=menu->end-menu->rows;
    for (size_t i=0;i<count;i++)
        if (menu->rows[i].select==open_voice) return 0;
    if (strcmp(chars(&menu->rows[count-1].label),"Exit Customizer")) return 0;
    CCRow *rows=menu->rows;
    if (menu->end==menu->limit) {
        rows=HeapAlloc(GetProcessHeap(),0,(count+1)*sizeof *rows);
        if (!rows) return 0;
        memcpy(rows,menu->rows,count*sizeof *rows);
    }
    rows[count]=rows[count-1];
    rows[count-1]=(CCRow){view("Voice"),open_voice};
    say("Voice row added, list reallocated",rows!=menu->rows);
    say("Voice row count",(unsigned)(count+1));
    menu->rows=rows;
    menu->end=rows+count+1;
    if (menu->limit<menu->end) menu->limit=menu->end;
    return 1;
}

// "Asajj Ventress - Saber Color 1": the character of the class and which saber is being colored.
static char saber_title_name[16]; /* character of the class being colored; drawn by the pad above the panel */
static char *saber_title(CharacterClass *row,int saber) {
    static char text[2][96];
    char *out=text[saber==2];
    const char *label=chars(&row->name),*style=strstr(label," (");
    size_t n=style?(size_t)(style-label):strlen(label);
    snprintf(out,sizeof text[0],"%.*s - Saber Color %d",(int)(n>60?60:n),label,saber);
    snprintf(saber_title_name,sizeof saber_title_name,"%.*s",(int)(n>15?15:n),label);
    return out;
}

static void apply_saber(void) {
    CCMenu *page=*current(0),*first=&saber_page.menu;
    if ((page!=first && page!=&right_page.menu) || (size_t)page->index>=ARRAYSIZE(saber_colors) ||
        (size_t)first->index>=ARRAYSIZE(saber_colors)) return;
    CharacterClass *row=selected_class(first->parent);
    if (!row) return;
    const char *path=chars(&row->prefab);
    if (page==first && class_blades(path,1)) {
        right_page.menu=*first;
        right_page.menu.title=view(saber_title(row,2));
        right_page.menu.index=0;
        show(&right_page,0);
        return;
    }
    SaberColors color={first->index,page->index};
    int expected=blade_count(path);
    *current(0)=first->parent;
    native_class();
    editor_color=color;
    if (on_character_loaded) on_character_loaded(color,0,expected);
}
static void choose_saber(void) {
    CharacterClass *row=selected_class(*current(0));
    if (!row) return;
    if (!blade_count(chars(&row->prefab))) {
        native_class();
        editor_color=shared_color(0);
        if (on_character_loaded) on_character_loaded(editor_color,0,0);
        return;
    }
    for (size_t i=0;i<ARRAYSIZE(saber_colors);i++)
        saber_rows[i]=(CCRow){view(saber_colors[i]),apply_saber};
    saber_page.menu=(CCMenu){.title=view(saber_title(row,1)),.rows=saber_rows,
        .end=saber_rows+ARRAYSIZE(saber_rows),.limit=saber_rows+ARRAYSIZE(saber_rows),
        .bottom=ARRAYSIZE(saber_rows)};
    show(&saber_page,0);
}

static int install_sabers(void) {
    CCMenu *menu=(CCMenu *)(custom_base+0x366e0);
    ClassList *list=(ClassList *)(custom_base+0x36520);
    if (*current(0) || *current(1) || !menu->rows || !list->first ||
        menu->end-menu->rows<20 || /* AClassExtras may have grown the list */
        list->end-list->first!=menu->end-menu->rows) return 0;
    native_class=(void (*)(void))(custom_base+0x1c990);
    for (CCRow *r=menu->rows;r<menu->end;r++)
        if (r->select!=native_class) return 0;
    if (!on_character_loaded) return 0;
    for (CCRow *r=menu->rows;r<menu->end;r++) r->select=choose_saber;
    return 1;
}
