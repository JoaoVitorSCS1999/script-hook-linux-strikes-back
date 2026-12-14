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
