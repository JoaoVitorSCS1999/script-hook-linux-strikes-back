// Voice and helmet effect chosen in the creator, independent of the class. The pad only writes the
// rules; LSWSSVoiceSwap.dll applies them at playback and LSWSSSubLog.dll renames the subtitle.
static char *voice_labels[]={"Default",
    "Obi-Wan",
    "Old Ben Kenobi",
    "Anakin",
    "Luke",
    "Leia",
    "Han Solo",
    "Lando",
    "Rey",
    "Finn",
    "Poe",
    "Yoda",
    "Darth Vader",
    "Darth Maul",
    "Kylo Ren",
    "Kylo (mask)",
    "Palpatine",
    "Count Dooku",
    "Phasma",
    "Clone Trooper",
    "Stormtrooper",
    "C-3PO",
    "Jar Jar",
    "Boba Fett",
    "Jango Fett",
    "Padme"};
static const char *voice_ids[]={"",
    "obiwan",
    "benkenobi",
    "anakin",
    "lukeskywalker",
    "leia",
    "hansolo",
    "lando",
    "rey",
    "finn",
    "poedameron",
    "yoda",
    "darthvader",
    "darthmaul",
    "kyloren",
    "kylorenmasked",
    "palpatine",
    "dooku",
    "phasma",
    "clonetrooper",
    "genmale4hi",
    "c3po",
    "jarjar",
    "bobafett",
    "jango",
    "padme"};
// A character model that carries each voice: loading it brings the voice into memory.
static const char *voice_models[]={"",
    "chars/minifig/obiwan/obiwan_padawan.prefab_baked",
    "chars/minifig/obiwan/obiwan_old.prefab_baked",
    "chars/minifig/anakin/anakin_burnt.prefab_baked",
    "chars/minifig/luke/luke_hoth.prefab_baked",
    "chars/minifig/leia/leia_hoth.prefab_baked",
    "chars/minifig/hansolo/hansolo_old.prefab_baked",
    "chars/minifig/lando/lando_ep9.prefab_baked",
    "chars/minifig/rey/rey.prefab_baked",
    "chars/minifig/finn/finn.prefab_baked",
    "chars/minifig/poedameron/poedameron_ep9.prefab_baked",
    "chars/minifig/luke/luke_yodaonback.prefab_baked",
    "chars/minifig/darthvader/darthvader.prefab_baked",
    "chars/minifig/darthmaul/darthmaul.prefab_baked",
    "chars/minifig/kyloren/kyloren_topless.prefab_baked",
    "chars/minifig/kyloren/kyloren.prefab_baked",
    "chars/minifig/palpatine/palpatine_red.prefab_baked",
    "chars/minifig/dooku/dooku.prefab_baked",
    "chars/minifig/captainphasma/captainphasma.prefab_baked",
    "chars/minifig/clonetrooper/clonetrooper.prefab_baked",
    "chars/minifig/stormtrooper/stormtrooper_firstorder.prefab_baked",
    "chars/minifig/c3po/c3po_slave.prefab_baked",
    "chars/minifig/jarjar/jarjar.prefab_baked",
    "chars/minifig/bobafett/bobafett_skiff.prefab_baked",
    "chars/minifig/jangofett/jangofett_clone.prefab_baked",
    "chars/minifig/padme/padme_bride.prefab_baked"};
// Values of the game's DX_Helmet parameter; "Default" leaves the character as it is, "None" removes the filter
// (the voice plugin matches the label to its own table, case-insensitively). Saved by label, so adding one is safe.
static char *helmet_labels[]={"Default","None","Stormtrooper","FOTrooper","CloneTrooper","ScoutTrooper"};
_Static_assert(ARRAYSIZE(voice_labels)==ARRAYSIZE(voice_ids) && ARRAYSIZE(voice_ids)==ARRAYSIZE(voice_models),"voice table");
typedef struct { int voice,effect; } Voice;
static Voice editor_voice;
#define VOICE_RULES "scripts/voiceswap.txt"
#define NAME_RULES "scripts/subname.txt"

static int voice_file(const char *path,const char *text) {
    FILE *f=fopen(path,"wb");
    if (!f) return 0;
    int ok=fputs(text,f)>=0;
    return !fclose(f) && ok;
}
static void voice_apply(Voice v) {
    char text[320];
    int n=0;
    text[0]=0;
    if (v.voice) n=snprintf(text,sizeof text,"player=%s\nload=%s\n",voice_ids[v.voice],voice_models[v.voice]);
    if (v.effect) snprintf(text+n,sizeof text-n,"effect.player=%s\n",helmet_labels[v.effect]);
    voice_file(VOICE_RULES,text);
}

static int voice_path(char *out,const char *dat) {
    size_t n=strlen(dat);
    if (n<4 || n+2>=MAX_PATH || _stricmp(dat+n-4,".dat")) return 0;
    memcpy(out,dat,n-4);
    strcpy(out+n-4,".voice");
    return 1;
}
// Companion file "<id or empty>,<effect>" next to the unchanged native .dat.
static int voice_save(const char *dat,Voice v) {
    char path[MAX_PATH],text[64];
    if (!voice_path(path,dat)) return 0;
    if (!v.voice && !v.effect) { DeleteFileA(path); return 1; }
    snprintf(text,sizeof text,"%s,%s",voice_ids[v.voice],helmet_labels[v.effect]);
    return voice_file(path,text);
}
static Voice voice_load(const char *dat) {
    char path[MAX_PATH],text[64]={0};
    Voice v={0,0};
    if (!voice_path(path,dat)) return v;
    FILE *f=fopen(path,"rb");
    if (!f) return v;
    size_t n=fread(text,1,sizeof text-1,f);
    fclose(f);
    char *comma=memchr(text,',',n);
    if (!comma) return v;
    *comma++=0;
    for (size_t i=1;i<ARRAYSIZE(voice_ids);i++)
        if (!strcmp(text,voice_ids[i])) v.voice=(int)i;
    for (size_t i=1;i<ARRAYSIZE(helmet_labels);i++)
        if (!strcmp(comma,helmet_labels[i])) v.effect=(int)i;
    return v;
}

// Subtitle speaker of the base model in the character record. Unknown models keep the game's name.
static const char *speaker_of(const char *dat) {
    static const char *const table[][2]={
        /* Verified in game (sublog.log): Obi-Wan Kenobi, Rey, H1-NT, Anakin Skywalker. The rest are guesses from the
         * prefab folder names: a wrong name only means no rename. The first match wins, so longer prefixes come first. */
        {"reysparents",NULL},{"obiwankenobi","Obi-Wan Kenobi"},{"obiwan","Obi-Wan Kenobi"},{"anakin","Anakin Skywalker"},
        {"darthvader","Darth Vader"},{"vaderhawaiianshirt","Darth Vader"},{"luke","Luke Skywalker"},
        {"hansolo","Han Solo"},{"han_20th","Han Solo"},{"leia","Princess Leia"},{"rey","Rey"},
        {"darthmaul","Darth Maul"},{"kyloren","Kylo Ren"},{"bensolo","Ben Solo"},{"ashokatano","Ahsoka Tano"},
        {"asajjventress","Asajj Ventress"},{"macewindu","Mace Windu"},{"quigonjinn","Qui-Gon Jinn"},
        {"dooku","Count Dooku"},{"moffgideon","Moff Gideon"},{"greefkarga","Greef Karga"},{"chewbacca","Chewbacca"},
        {"beckett","Tobias Beckett"},{"bobafett_mando","Boba Fett"},{"bobafett","Boba Fett"},
        {"h1nt","H1-NT"},{"c3po","C-3PO"},{"r3po","R3-PO"},{"k3po","K-3PO"},{"e3po","E-3PO"},{"tc14","TC-14"},
        {"4lom","4-LOM"},{"zuckuss","Zuckuss"},{"bossk","Bossk"},{"dengar","Dengar"},{"greedo","Greedo"},
        {"jangofett","Jango Fett"},{"lando","Lando Calrissian"},{"padme","Padme Amidala"},{"queenamidala","Queen Amidala"},
        {"jarjar","Jar Jar Binks"},{"palpatine","Emperor Palpatine"},{"darthsidious","Darth Sidious"},
        {"emperorbeach","Emperor Palpatine"},{"snoke","Supreme Leader Snoke"},{"hux","General Hux"},
        {"captainphasma","Captain Phasma"},{"finnhawaiianshirt","Finn"},{"finn","Finn"},{"poedameron","Poe Dameron"},
        {"rose","Rose Tico"},{"dj","DJ"},{"jannah","Jannah"},{"zorribliss","Zorii Bliss"},
        {"tarkin","Grand Moff Tarkin"},{"monmothma","Mon Mothma"},{"admiralackbar","Admiral Ackbar"},
        {"wedgeantilles","Wedge Antilles"},{"biggsdarklighter","Biggs Darklighter"},{"owenlars","Owen Lars"},
        {"shmi","Shmi Skywalker"},{"bailorgana","Bail Organa"},{"plokoon","Plo Koon"},
        {"kiadimundi","Ki-Adi-Mundi"},{"kitfisto","Kit Fisto"},{"aaylasecura","Aayla Secura"},
        {"luminaraunduli","Luminara Unduli"},{"barrissoffee","Barriss Offee"},{"shaakti","Shaak Ti"},
        {"generalcody","Commander Cody"},{"captainrex","Captain Rex"},{"commandergree","Commander Gree"},
        {"savageoppress","Savage Opress"},{"garsaxon","Gar Saxon"},{"nutegunray","Nute Gunray"},
        {"generalgrievous","General Grievous"},
        {"themandalorian","The Mandalorian"},{"caradune","Cara Dune"},{"bokatan","Bo-Katan Kryze"},
        {"fennicshand","Fennec Shand"},{"cadbane","Cad Bane"},{"cobbvanth","Cobb Vanth"},{"pelimotto","Peli Motto"},
        {"blackkrrsantan","Black Krrsantan"},{"fifthbrother","Fifth Brother"},{"thirdsister","Third Sister"},
        {"thegrandinquisitor","The Grand Inquisitor"},{"ezrabridger","Ezra Bridger"},{"herasyndulla","Hera Syndulla"},
        {"kananjarrus","Kanan Jarrus"},{"sabinewren","Sabine Wren"},{"thrawn","Grand Admiral Thrawn"},
        {"hunter","Hunter"},{"crosshair","Crosshair"},{"echo","Echo"},{"tech","Tech"},{"wrecker","Wrecker"},
        {"cassianandor","Cassian Andor"},{"andor","Cassian Andor"},{"bix","Bix Caleen"},{"dedra","Dedra Meero"},
        {"luthenrael","Luthen Rael"},{"syrilkarn","Syril Karn"},{"jynerso","Jyn Erso"},{"bazemalbus","Baze Malbus"},
        {"bodhirook","Bodhi Rook"},{"chirrutinwe","Chirrut Imwe"},{"directorkrennick","Director Krennic"},
        {"enfysnest","Enfys Nest"},{"qira","Qi'ra"},{"chewbacca_young","Chewbacca"}};
    char field[MAX_PATH]={0};
    FILE *f=fopen(dat,"rb");
    if (!f) return NULL;
    size_t n=fread(field,1,sizeof field-1,f);
    fclose(f);
    if (n<3 || field[0]!='"') return NULL;
    char *end=strchr(field+1,'"');
    if (!end) return NULL;
    *end=0;
    char *file=strrchr(field+1,'/');
    file=file?file+1:field+1;
    for (size_t i=0;i<ARRAYSIZE(table);i++)
        if (!_strnicmp(file,table[i][0],strlen(table[i][0]))) return table[i][1];
    return NULL;
}
static uintptr_t (*name_player)(void); // Script Hook GetPlayerEntity, bound by bind_sabers
static ULONGLONG custom_loaded_at; // when that happened
static uintptr_t custom_loaded_player; // the player entity right after a character was loaded from a file
// "Speaker=<character file name>[|<player entity>]"; an empty file restores the game's names.
static void name_apply(const char *dat) {
    char text[MAX_PATH+64]={0};
    const char *speaker=speaker_of(dat),*name=strrchr(dat,'/');
    name=name?name+1:dat;
    int n=(int)strlen(name)-4;
    unsigned long long entity=name_player ? (unsigned long long)name_player() : 0;
    /* "|entity" ties the rule to the player the character was loaded into: switching characters ends the rename. */
    if (speaker && n>0) snprintf(text,sizeof text,entity ? "%s=%.*s|%llx\n" : "%s=%.*s\n",speaker,n,name,entity);
    voice_file(NAME_RULES,text);
}
