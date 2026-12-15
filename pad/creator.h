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

/* One reusable child page. Native Back follows parent without applying a class. */
static Page saber_page;

static CCRow saber_rows[ARRAYSIZE(saber_colors)];

static void (*native_class)(void);

static CharacterClass *selected_class(CCMenu *menu) {
    ClassList *list=(ClassList *)(custom_base+0x36520);
    if (menu!=(CCMenu *)(custom_base+0x366e0) || menu->index<0 ||
        menu->index>=list->end-list->first) return NULL;
    return list->first+menu->index;
}

static void apply_saber(void) {
    CCMenu *page=&saber_page.menu;
    if (*current(0)!=page || !selected_class(page->parent) || page->index<0 ||
        (size_t)page->index>=ARRAYSIZE(saber_colors)) return;
    int color=page->index;
    int expected=blade_count(chars(&selected_class(page->parent)->prefab));
    *current(0)=page->parent;
    native_class();
    editor_color=color;
    if (on_character_loaded) on_character_loaded(color,0,expected);
}
static void choose_saber(void) {
    CharacterClass *row=selected_class(*current(0));
    if (!row) return;
    if (!blade_count(chars(&row->prefab))) {
        native_class();
        editor_color=0;
        if (on_character_loaded) on_character_loaded(0,0,0);
        return;
    }
    for (size_t i=0;i<ARRAYSIZE(saber_colors);i++)
        saber_rows[i]=(CCRow){view(saber_colors[i]),apply_saber};
    saber_page.menu=(CCMenu){.title=view("Saber Color"),.rows=saber_rows,
        .end=saber_rows+ARRAYSIZE(saber_rows),.limit=saber_rows+ARRAYSIZE(saber_rows),
        .bottom=ARRAYSIZE(saber_rows)};
    show(&saber_page,0);
}

static int install_sabers(void) {
    CCMenu *menu=(CCMenu *)(custom_base+0x366e0);
    ClassList *list=(ClassList *)(custom_base+0x36520);
    if (*current(0) || *current(1) || !menu->rows || !list->first ||
        (menu->end!=menu->rows+20 && menu->end!=menu->rows+21) ||
        list->end-list->first!=menu->end-menu->rows) return 0;
    native_class=(void (*)(void))(custom_base+0x1c990);
    for (CCRow *r=menu->rows;r<menu->end;r++)
        if (r->select!=native_class) return 0;
    if (!on_character_loaded) return 0;
    for (CCRow *r=menu->rows;r<menu->end;r++) r->select=choose_saber;
    return 1;
}
