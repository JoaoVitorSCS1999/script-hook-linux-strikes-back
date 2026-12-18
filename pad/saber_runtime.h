// March 2023 Steam build. All entity traversal and rendering runs on the game thread.
typedef uintptr_t Addr;
typedef struct { float r,g,b; } SaberRGB;
enum { CORE, GLOW, LIGHT, TRAIL, COUNT };
#define C(r,g,b) {r/255.f,g/255.f,b/255.f}
// Donor order matches saber_colors. Default never invokes the setters.
static const SaberRGB palette[][COUNT]={
    {{0}},
    {C(92,92,255),C(0,128,255),C(0,128,255),C(67,161,255)},
    {C(108,255,92),C(0,255,59),C(89,255,85),C(67,255,67)},
    {C(190,92,255),C(153,0,255),C(161,21,255),C(162,67,255)},
    {C(255,241,92),C(255,232,0),C(136,129,24),C(255,241,67)},
    {C(255,90,95),C(255,0,7),C(253,34,40),C(255,67,67)},
    {C(242,249,255),C(179,184,188),C(242,249,255),C(242,249,255)}
};
#undef C
_Static_assert(ARRAYSIZE(palette)==ARRAYSIZE(saber_colors),"palette size");
static void (*set_light)(void *,Addr,const SaberRGB *);
static Addr game;
static void (*set_rgb)(void *,Addr,const SaberRGB *);
static Addr (*player)(void);
static BOOLEAN (*saber_api_ready)(void);
static void (*dispatch)(void (*)(void));
static int read_at(Addr a,void *dst,size_t n) {
    SIZE_T got;
    return a>=65536 && ReadProcessMemory(GetCurrentProcess(),(void *)a,dst,n,&got) && got==n;
}
static Addr ptr(Addr a) {
    Addr v;
    return read_at(a,&v,sizeof v)?v:0;
}
static int named(Addr field,const char *s) {
    char buf[96];
    size_t len=strlen(s)+1;
    return len<=sizeof buf && read_at(ptr(field),buf,len) && !memcmp(buf,s,len);
}
static Addr component(Addr entity,Addr type) {
    if (!entity) return 0;
    Addr c=ptr(entity+0x88);
    for (int i=0;c && c!=entity+0x50 && i<512;i++,c=ptr(c+0x30))
        if (ptr(c)==game+type) return c;
    return 0;
}
static Addr trail_property(Addr fx) {
    if (!fx || ptr(ptr(fx+0x128))!=fx) return 0;
    // Property storage order varies between loads. Use the emitter's pointer range.
    Addr first=ptr(fx+0x140),end=ptr(fx+0x148);
    if (!first || end<=first || end-first>64*sizeof(Addr) || (end-first)%sizeof(Addr)) return 0;
    for (Addr a=first;a<end;a+=sizeof(Addr)) {
        Addr entry=ptr(a);
        if (ptr(entry)==game+0x4213268 && named(entry+16,"TrailColour")) return entry;
    }
    return 0;
}
static void apply(int index,Addr p,const SaberRGB *color) {
    if (index==LIGHT) set_light(NULL,p,color);
    else if (index==TRAIL) {
        // Per-emitter blackboard input. Preserve the alpha channel.
        memcpy((void *)(p+32),color,sizeof *color);
    } else set_rgb(NULL,p,color);
}
static int matches(int index,Addr p,const SaberRGB *color) {
    SaberRGB value;
    Addr field=index==LIGHT?ptr(p+0x90)+0x50:p+32;
    return read_at(field,&value,sizeof value) && !memcmp(&value,color,sizeof value);
}
static int setup_sabers(Addr base) {
    game=base;
    IMAGE_NT_HEADERS *nt=(void *)(base+((IMAGE_DOS_HEADER *)base)->e_lfanew);
    if (nt->FileHeader.TimeDateStamp!=0x641b2456 || nt->OptionalHeader.SizeOfImage!=0x659d000) return 0;
    set_rgb=(void *)(base+0x34a7a80);
    set_light=(void *)(base+0x34a6730);
    return !memcmp((void *)set_light,"\x40\x53\x48\x83\xec\x40",6) &&
        !memcmp((void *)set_rgb,"\xe9\x0b\x13\xfe\xff",5);
}

static int tint(int part,Addr p,int color) {
    const SaberRGB *target=&palette[color][part];
    if (matches(part,p,target)) return 1;
    apply(part,p,target);
    return matches(part,p,target);
}

static int tint_model(Addr c,int color) {
    if (ptr(c+0x58)!=game+0x4334e10 || !(ptr(c+0x40)&32) || (ptr(c+0x338)&32) ||
        ptr(ptr(ptr(c+0x88))+0x160)!=game+0x3428320) return 0;
    Addr a=ptr(c+0x228),end=ptr(c+0x230);
    if (!a || end<=a || end-a>192*100 || (end-a)%192) return 0;
    int cores=0;
    for (Addr p=a;p<end;p+=192) {
        Addr flags=ptr(p+0xb0);
        if (ptr(p+0xa8)!=c+0x58 || ((flags>>21)&255)!=3 || (flags&8)) continue;
        if (named(p,"g_Saber_Color_A @ Slot 0 : vfx_defaultlightsaber_mat"))
            cores+=tint(CORE,p,color);
        else if (named(p,"g_parameter3_0_A @ Slot 0 : vfx_items_defaultlsglow") ||
                 named(p,"g_parameter3_0_A @ Slot 0 : vfx_items_kylolsglow") ||
                 named(p,"g_parameter3_0_A @ Slot 0 : vfx_item_lightsaberkyloren3"))
            tint(GLOW,p,color);
        if (ptr(c+0x228)!=a || ptr(c+0x230)!=end) break;
    }
    return cores;
}

// Visit only children of the current player. Both holstered and drawn items
// occur here, with a distinct FX subtree for each blade of a dual class.
static int visit_sabers(Addr e,SaberColors colors,int depth,int inside,int *budget) {
    if (depth>14 || *budget<=0 || ptr(e)!=game+0x41e8b90) return 0;
    // Prefab order differs between classes. Resolve the hand on the item,
    // and pass its color only to descendants of that item.
    if (colors.left!=colors.right) {
        if (named(e+0x60,"AsajjjVentress_DualLightsaber_Left") || named(e+0x60,"DualLightsaber_AhsokaTano_L"))
            colors=shared_color(colors.left);
        else if (named(e+0x60,"AsajjjVentress_DualLightsaber_Right") || named(e+0x60,"DualLightsaber_AhsokaTano_R"))
            colors=shared_color(colors.right);
    }
    int color=colors.left==colors.right?colors.left:0;
    if (named(e+0x60,"VFX_Item_DefaultLightsaber") ||
        named(e+0x60,"VFX_Item_KyloRenLightSaber1") ||
        named(e+0x60,"VFX_Item_BlackLightSaber")) inside=1;
    if (inside && !color) return 0;
    if (inside && named(e+0x60,"Lighsaber_Light")) {
        Addr light=component(e,0x43339c0);
        if (light && ptr(light+0x58)==game+0x4333ae0 && ptr(light+0x90)) tint(LIGHT,light,color);
    }
    if (inside && named(e+0x60,"Trail")) {
        Addr trail=trail_property(component(e,0x4215958));
        if (trail) tint(TRAIL,trail,color);
    }
    int cores=0;
    for (Addr c=ptr(e+0x88);c && c!=e+0x50 && --*budget>0;c=ptr(c+0x30)) {
        Addr vt=ptr(c);
        if (vt==game+0x41e8b90) cores+=visit_sabers(c,colors,depth+1,inside,budget);
        else if (inside && vt==game+0x4334cb8) cores+=tint_model(c,color);
    }
    return cores;
}

// The native callbacks wait for the character swap. Bind the request to that
// player only. Retry a partially constructed rig for a bounded period.
static struct {
    Addr entity;
    SaberColors color;
    int expected,play;
    ULONGLONG until,next;
} request;
static volatile LONG queued;
static SRWLOCK saber_lock=SRWLOCK_INIT;
static void character_loaded(SaberColors color,int play,int expected) {
    custom_loaded_player=player ? (uintptr_t)player() : 0;
    custom_loaded_at=GetTickCount64();
    AcquireSRWLockExclusive(&saber_lock);
    request.expected=0;
    if (expected && colored(color) && (size_t)color.left<ARRAYSIZE(palette) &&
        (size_t)color.right<ARRAYSIZE(palette) && saber_api_ready()) {
        request.entity=player();
        if (request.entity) {
            request.expected=color.left==color.right?expected:!!color.left+!!color.right;
            say("Saber left",color.left);
            say("Saber right",color.right);
            request.play=play;
            request.next=0;
            request.until=GetTickCount64()+10000;
            request.color=color;
        }
    }
    ReleaseSRWLockExclusive(&saber_lock);
}
static void color_frame(void) {
    if (TryAcquireSRWLockExclusive(&saber_lock)) {
        if (request.expected) {
            if (!saber_api_ready() || GetTickCount64()>request.until || player()!=request.entity ||
                (!request.play && *(volatile int *)(custom_base+0x35f60)!=2)) {
                say("Saber cancelled or timed out",request.expected);
                request.expected=0;
            }
            else {
                int budget=4096;
                int cores=visit_sabers(request.entity,request.color,0,0,&budget);
                if (cores>=request.expected) {
                    say("Saber blades verified",cores);
                    request.expected=0;
                } else request.next=GetTickCount64()+400;
            }
        }
        ReleaseSRWLockExclusive(&saber_lock);
    }
    InterlockedExchange(&queued,0);
}
static void poll_sabers(ULONGLONG now) {
    if (!TryAcquireSRWLockShared(&saber_lock)) return;
    int due=request.expected && now>=request.next && !InterlockedCompareExchange(&queued,1,0);
    ReleaseSRWLockShared(&saber_lock);
    if (due) dispatch(color_frame);
}
static int bind_sabers(void) {
    HMODULE hook=(HMODULE)module_at("ScriptHookLSWSS.dll",HOOK_STAMP);
    if (!hook || !setup_sabers((Addr)GetModuleHandleA(NULL))) return 0;
    player=(void *)GetProcAddress(hook,"GetPlayerEntity");
    saber_api_ready=(void *)GetProcAddress(hook,"APIParserDone");
    dispatch=(void *)GetProcAddress(hook,"GameMainThreadCallFunc");
    if (!player || !saber_api_ready || !dispatch) return 0;
    on_character_loaded=character_loaded;
    name_player=(uintptr_t (*)(void))(void *)player;
    return 1;
}
