// Map the actual game without startup. Only the renderer callbacks are simulated.
#include <assert.h>
#include "pad/pad.c"
static Addr root[32],fx[2][32],model[2][112],params[2][48],renderer[64],rt[50];
static int notifications;
static Addr live;
static Addr current_player(void) { return live; }
static BOOLEAN yes(void) { return TRUE; }
static BOOLEAN skip(void *owner) { (void)owner; return FALSE; }
static void notify(void *owner,Addr param) {
    assert(ptr(param+0xa8)==(Addr)owner);
    notifications++;
}
static void mock_renderer(void *unused,Addr p,const SaberRGB *color) {
    Addr table[6]={[3]=(Addr)notify,[5]=(Addr)skip};
    Addr owner=(Addr)table;
    Addr *slot=(Addr *)(p+0xa8),old=*slot;
    *slot=(Addr)&owner;
    ((void (*)(void *,Addr,const SaberRGB *))(game+0x34a7a80))(unused,p,color);
    *slot=old;
}
static void immediate(void (*f)(void)) { f(); }
int main(int argc,char **argv) {
    assert(argc==2);
    assert(setup_sabers((Addr)LoadLibraryExA(argv[1],NULL,DONT_RESOLVE_DLL_REFERENCES)));
    static BYTE base[0x37000];
    custom_base=base;
    *(CCString *)(base+0x35fe0)=view("additionalcontent/cp_clonewars/chars/minifig/asajjventress/asajjventress.prefab_baked");
    *(int *)(base+0x35f60)=2;
    player=current_player;
    live=(Addr)root;
    saber_api_ready=yes;
    set_rgb=mock_renderer;
    dispatch=immediate;
    root[0]=game+0x41e8b90;
    root[17]=(Addr)fx[0];
    fx[0][6]=(Addr)fx[1];
    renderer[0]=(Addr)rt;
    rt[44]=game+0x3428320;
    for (int i=0;i<2;i++) {
        fx[i][0]=root[0];
        fx[i][12]=(Addr)"VFX_Item_DefaultLightsaber";
        fx[i][17]=(Addr)model[i];
        model[i][0]=game+0x4334cb8;
        model[i][11]=game+0x4334e10;
        model[i][8]=32;
        model[i][17]=(Addr)renderer;
        model[i][69]=(Addr)params[i];
        model[i][70]=(Addr)(params[i]+48);
        for (int j=0;j<2;j++) {
            Addr *p=params[i]+24*j;
            p[0]=j?(Addr)"g_parameter3_0_A @ Slot 0 : vfx_items_defaultlsglow":
                   (Addr)"g_Saber_Color_A @ Slot 0 : vfx_defaultlightsaber_mat";
            p[21]=(Addr)(model[i]+11);
            p[22]=3<<21;
        }
    }
    for (int i=1;i<=6;i++) {
        character_loaded(shared_color(i),i%2,2);
        assert(request.expected==2);
        poll_sabers(GetTickCount64());
        assert(!request.expected && notifications==i*4);
        for (int j=0;j<2;j++) {
            assert(matches(CORE,(Addr)params[j],palette[i]+CORE));
            assert(matches(GLOW,(Addr)(params[j]+24),palette[i]+GLOW));
        }
    }
    character_loaded(shared_color(0),0,2);
    poll_sabers(GetTickCount64());
    character_loaded(shared_color(4),1,2);
    live=0;
    poll_sabers(GetTickCount64());
    assert(!request.expected && notifications==24);
    Addr hand[2][32]={{0}};
    root[17]=(Addr)hand[0];
    hand[0][6]=(Addr)hand[1];
    fx[0][6]=0;
    for (int i=0;i<2;i++) {
        hand[i][0]=root[0];
        hand[i][17]=(Addr)fx[i];
    }
    live=(Addr)root;
    hand[0][12]=(Addr)"AsajjjVentress_DualLightsaber_Right";
    hand[1][12]=(Addr)"AsajjjVentress_DualLightsaber_Left";
    character_loaded((SaberColors){4,3},0,2);
    poll_sabers(GetTickCount64());
    assert(!request.expected && matches(CORE,(Addr)params[0],palette[3]));
    assert(matches(GLOW,(Addr)(params[1]+24),palette[4]+GLOW));
    hand[0][12]=(Addr)"DualLightsaber_AhsokaTano_L";
    hand[1][12]=(Addr)"DualLightsaber_AhsokaTano_R";
    character_loaded((SaberColors){1,2},1,2);
    poll_sabers(GetTickCount64());
    assert(!request.expected && matches(CORE,(Addr)params[0],palette[1]));
    assert(matches(GLOW,(Addr)(params[1]+24),palette[2]+GLOW));
    character_loaded((SaberColors){0,4},1,2);
    poll_sabers(GetTickCount64());
    assert(!request.expected && matches(CORE,(Addr)params[0],palette[1]));
    assert(matches(CORE,(Addr)params[1],palette[4]));
    puts("Ventress and Ahsoka opposite order and one default hand passed");
    puts("Dual native setters, six colors, default and stale player cancellation passed");
}
