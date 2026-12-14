/* Test-only DLL copy has its game worker disabled by test_creator.py. */
#include <math.h>
#include <assert.h>
#include <setjmp.h>
static jmp_buf ready;
#include "pad/pad.c"

static void subtitle(const char *text,float duration) {}
static float left, width;
static int capture(float x,float y,float w,float h,int r,int g,int b,int a,char flag) {
    left=x;
    width=w;
    return 123;
}
static BYTE *stop;
static LONG CALLBACK stop_after_classes(EXCEPTION_POINTERS *e) {
    if (e->ExceptionRecord->ExceptionCode==EXCEPTION_BREAKPOINT &&
        e->ExceptionRecord->ExceptionAddress==stop)
        longjmp(ready,1);
    return EXCEPTION_CONTINUE_SEARCH;
}
int main(void) {
    BYTE *base=(BYTE *)LoadLibraryA(".\\CharacterCustomizer.dll");
    assert(base && stamp_of((HMODULE)base)==CUSTOM_STAMP);
    ClassList *list=(ClassList *)(base+0x36520);
    assert(list->end==list->first+20 && list->limit==list->first+21);
    CharacterClass first[20];
    memcpy(first,list->first,sizeof first);
    stop=base+0x1a19f;
    void *handler=AddVectoredExceptionHandler(1,stop_after_classes);
    assert(handler);
    if (!setjmp(ready)) ((void (*)(void))(base+0x19690))();
    RemoveVectoredExceptionHandler(handler);
    CCMenu *menu=(CCMenu *)(base+0x366e0);
    assert(menu->rows && menu->end-menu->rows==20);
    printf("Class menu capacity %lld\n",(long long)(menu->limit-menu->rows));
    assert(!add_ventress(base));
    FILE *marker=fopen("CP_CLONEWARS.DAT","wb");
    assert(marker);
    fclose(marker);
    add_rect=capture;
    add_rect_fn *draw=(add_rect_fn *)(base+0x363a8);
    *draw=capture;
    *(CCMenu **)(base+0x36340)=menu;
    setup_creator();
    assert(list->end==list->first+20);
    *(CCMenu **)(base+0x36340)=NULL;
    Sleep(1050);
    setup_creator();
    setup_creator();
    assert(station_press(XINPUT_GAMEPAD_B,1,0));
    assert(!station_press(XINPUT_GAMEPAD_X,1,0));
    assert(!station_press(XINPUT_GAMEPAD_B,0,0));
    assert(!station_press(XINPUT_GAMEPAD_B,1,1));
    press('F');
    Sleep(15);
    assert(key_for_custom('F') & 1);
    assert(key_for_custom('F') & 0x8000);
    release('F');
    assert(list->end==list->limit && !memcmp(first,list->first,sizeof first));
    assert(!add_ventress(base));
    assert(strstr(chars(&list->first[20].name),"Asajj Ventress"));
    assert(strstr(chars(&list->first[20].prefab),"/asajjventress.prefab_baked"));
    assert(menu->end-menu->rows==21);
    assert(!strcmp(chars(&menu->rows[20].label),chars(&list->first[20].name)));
    assert(menu->rows[20].select==menu->rows[19].select);
    assert(*draw==menu_rect);
    /* The real writer consumes an owning name and posts a subtitle. */
    *(void (**)(const char *,float))(base+0x363d0)=subtitle;
    assert(CreateDirectoryA("scripts",NULL));
    assert(CreateDirectoryA(ROOT,NULL));
    assert(CreateDirectoryA(ROOT "Pack",NULL));
    strcpy(save_dir,"Pack/");
    for (int i=0;i<2;i++) {
        CCString src=view("Native writer test"), owned;
        ((void (*)(CCString *,CCString *))(base+0x2eb0))(&owned,&src);
        ((void (*)(CCString *))(base+0x165f0))(&owned);
        assert(owned.len==0 && owned.cap==15);
    }
    assert(GetFileAttributesA(ROOT "Pack/Native writer test.dat")!=INVALID_FILE_ATTRIBUTES);
    assert(GetFileAttributesA(ROOT "Pack/Native writer test (2).dat")!=INVALID_FILE_ATTRIBUTES);
    puts("Native writer and duplicate handling passed");
    Page page={0};
    roots[1]=&page;
    *current(1)=&page.menu;
    strcpy(page.dir,"Custom Characters Pack V2.5/");
    measure_heading(&page);
    assert(!strcmp(page.dir,page.heading));
    assert((*draw)(0.725f,0.04f,0.11f,0.035f,233,255,255,255,0)==123);
    printf("Title %.1f px\n",width*1920);
    assert(width*1920>326 && width<=0.25f && fabsf(left+width/2-0.78f)<0.0001f);
    (*draw)(0.725f,0.05f,0.11f,0.035f,233,255,255,255,0);
    assert(width==0.11f);
    memset(page.dir,'W',200);
    page.dir[200]=0;
    measure_heading(&page);
    assert(strlen(page.dir)==200 && strstr(page.heading,"..."));
    *current(1)=NULL;
    roots[1]=NULL;
    puts("Native class table, repeat setup and title sizing passed");
}
