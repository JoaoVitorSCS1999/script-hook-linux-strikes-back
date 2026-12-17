// The creator names classes by role ("Jedi (Blue Lightsaber)"). Each class is really a character's
// model and abilities, so show that character. Labels are rewritten in the customizer's own tables.
typedef struct { const char *stem, *label; } ClassName;
static const ClassName class_names[]={
    {"Civ_Coruscant_Duros_A","Civilian (Unarmed)"},
    {"ObiWan_Padawan","Obi-Wan Kenobi (Lightsaber)"},
    {"QuiGonJinn","Qui-Gon Jinn (Lightsaber)"},
    {"MaceWindu","Mace Windu (Lightsaber)"},
    {"rey_ep9_orangesaber","Rey (Lightsaber)"},
    {"ashokatano","Ahsoka Tano (Dual Sabers)"},
    {"Luke_Tatooine","Luke Skywalker (Blaster)"},
    {"Rebel_Trooper_A","Rebel Trooper (Blaster Rifle)"},
    {"TuskenRaider","Tusken Raider (Scavenger)"},
    {"HanSolo_Cantina","Han Solo (Blaster)"},
    {"chewbacca","Chewbacca (Bowcaster)"},
    {"beckett","Tobias Beckett (Dual Blasters)"},
    {"greefkarga","Greef Karga (Dual Blasters)"},
    {"BobaFett_Skiff","Boba Fett (Jetpack)"},
    {"moffgideon","Moff Gideon (Darksaber)"},
    {"Stormtrooper","Stormtrooper (Blaster Rifle)"},
    {"darthvader_20th","Darth Vader (Lightsaber)"},
    {"Dooku","Count Dooku (Lightsaber)"},
    {"KyloRen","Kylo Ren (Lightsaber)"},
    {"DarthMaul","Darth Maul (Double Saber)"},
    {"asajjventress","Asajj Ventress (Dual Sabers)"},
};
static const char *class_label(const char *prefab) {
    const char *file=strrchr(prefab,'/');
    file=file?file+1:prefab;
    for (size_t i=0;i<ARRAYSIZE(class_names);i++) {
        size_t n=strlen(class_names[i].stem);
        if (!_strnicmp(file,class_names[i].stem,n) && !_stricmp(file+n,".prefab_baked")) return class_names[i].label;
    }
    return NULL;
}
// Replaces an owned string with the customizer's own destructor and copy constructor.
static void own_text(BYTE *base,CCString *slot,const char *text) {
    CCString src=view((char *)text);
    ((void (*)(CCString *))(base+0x2dd0))(slot);
    ((void (*)(CCString *,CCString *))(base+0x2eb0))(slot,&src);
}
// Idempotent. Only while no menu is open, and only when the table and the menu rows agree.
static int rename_classes(BYTE *base) {
    ClassList *list=(ClassList *)(base+0x36520);
    CCMenu *menu=(CCMenu *)(base+0x366e0);
    if (!list->first || !menu->rows || list->end-list->first!=menu->end-menu->rows) return 0;
    int changed=0;
    for (CharacterClass *c=list->first;c<list->end;c++) {
        const char *label=class_label(chars(&c->prefab));
        CCRow *row=menu->rows+(c-list->first);
        if (!label || (!strcmp(chars(&c->name),label) && !strcmp(chars(&row->label),label))) continue;
        own_text(base,&c->name,label);
        own_text(base,&row->label,label);
        changed++;
    }
    return changed;
}
