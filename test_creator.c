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
static const char *expected;
static int selections;
static SaberColors chosen;
static void capture_color(SaberColors color,int play,int blades) { assert(!play && blades==blade_count(expected)); chosen=color; }
static void capture_class(void) {
    CharacterClass *row=selected_class(*current(0));
    assert(row && !strcmp(chars(&row->prefab),expected));
    selections++;
}
static BYTE *stop;
static LONG CALLBACK stop_after_classes(EXCEPTION_POINTERS *e) {
    if (e->ExceptionRecord->ExceptionCode==EXCEPTION_BREAKPOINT &&
        e->ExceptionRecord->ExceptionAddress==stop)
        longjmp(ready,1);
    return EXCEPTION_CONTINUE_SEARCH;
}
int main(void) {
    on_character_loaded=capture_color;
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
    puts("checking input");
    press('F');
    Sleep(15);
    assert(key_for_custom('F') & 1);
    assert(key_for_custom('F') & 0x8000);
    release('F');
    assert(list->end==list->limit);
    /* setup_creator now renames classes: models are untouched, names are replaced by the character's */
    for (int i=0;i<20;i++) assert(!strcmp(chars(&first[i].prefab),chars(&list->first[i].prefab)));
    assert(!add_ventress(base));
    assert(strstr(chars(&list->first[20].name),"Asajj Ventress"));
    assert(strstr(chars(&list->first[20].prefab),"/asajjventress.prefab_baked"));
    assert(menu->end-menu->rows==21);
    assert(!strcmp(chars(&menu->rows[20].label),chars(&list->first[20].name)));
    assert(menu->rows[20].select==menu->rows[19].select);
    assert(*draw==menu_rect);
    assert(menu->rows[20].select==choose_saber);
    puts("checking classes");
    {   /* classes are named after their character, in the table and in the menu rows */
        assert(!rename_classes(base)); /* setup_creator already renamed all 21 */
        assert(!strcmp(chars(&list->first[1].name),"Obi-Wan Kenobi (Lightsaber)"));
        assert(!strcmp(chars(&menu->rows[1].label),"Obi-Wan Kenobi (Lightsaber)"));
        assert(!strcmp(chars(&list->first[20].name),"Asajj Ventress (Dual Sabers)"));
        assert(!strcmp(chars(&menu->rows[20].label),chars(&list->first[20].name)));
        assert(menu->rows[1].select==choose_saber && menu->rows[20].select==choose_saber);
        puts("Class names passed");
    }
    native_class=capture_class;
    *current(0)=menu;
    int count=0;
    for (int i=0;i<21;i++) {
        menu->index=i;
        expected=chars(&list->first[i].prefab);
        int previous=selections;
        menu->rows[i].select();
        if ((i>=1 && i<=5) || i==14 || i>=16) {
            count++;
            CCMenu *page=*current(0);
            assert(page!=menu && page->parent==menu && page->end==page->rows+7);
            assert(strstr(chars(&page->title)," - Saber Color 1"));
            assert(!strcmp(chars(&page->rows[4].label),"Yellow"));
            assert(previous==selections);
            *current(0)=menu; // back
            for (int c=6;c>=0;c--) {
                menu->rows[i].select();
                assert(page->index==0);
                page->index=c;
                page->rows[c].select();
                int other=c;
                if (i==5 || i==20) {
                    CCMenu *right=*current(0);
                    {
                        char want[96];
                        const char *label=chars(&list->first[i].name);
                        snprintf(want,sizeof want,"%.*s - Saber Color 1",(int)(strstr(label," (")-label),label);
                        assert(!strcmp(chars(&page->title),want));
                    }
                    {
                        char want[96];
                        const char *label=chars(&list->first[i].name);
                        snprintf(want,sizeof want,"%.*s - Saber Color 2",(int)(strstr(label," (")-label),label);
                        assert(right->parent==page && !strcmp(chars(&right->title),want));
                    }
                    assert(selections==previous);
                    *current(0)=right->parent;
                    assert(page->index==c);
                    page->rows[c].select();
                    other=6-c;
                    right->index=other;
                    right->rows[other].select();
                }
                assert(chosen.left==c && chosen.right==other && *current(0)==menu);
                assert(editor_color.left==c && editor_color.right==other);
                previous++;
                assert(chars(&list->first[i].prefab)==expected && selections==previous);
            }
        } else assert(selections==previous+1 && !colored(chosen) && !colored(editor_color));
    }
    assert(count==11);
    *current(0)=NULL;
    puts("Saber color, default and class isolation passed");
    /* The real writer consumes an owning name and posts a subtitle. */
    *(void (**)(const char *,float))(base+0x363d0)=subtitle;
    assert(CreateDirectoryA("scripts",NULL));
    assert(CreateDirectoryA(ROOT,NULL));
    assert(CreateDirectoryA(ROOT "Pack",NULL));
    strcpy(save_dir,"Pack/");
    for (int i=0;i<2;i++) {
        editor_color=shared_color(i?0:4);
        CCString src=view("Native writer test"), owned;
        ((void (*)(CCString *,CCString *))(base+0x2eb0))(&owned,&src);
        ((void (*)(CCString *))(base+0x165f0))(&owned);
        assert(owned.len==0 && owned.cap==15);
    }
    assert(GetFileAttributesA(ROOT "Pack/Native writer test.dat")!=INVALID_FILE_ATTRIBUTES);
    assert(GetFileAttributesA(ROOT "Pack/Native writer test (2).dat")!=INVALID_FILE_ATTRIBUTES);
    assert(saved_color(ROOT "Pack/Native writer test.dat").left==4);
    assert(saved_color(ROOT "Pack/Native writer test (2).dat").right==0);
    {
    /* The Voice row goes above "Exit Customizer" and opens two pages that return to the root. */
    static CCRow fake_rows[3];
    fake_rows[0]=(CCRow){view("Character Class"),NULL};
    fake_rows[1]=(CCRow){view("Exit Customizer"),NULL};
    static CCMenu root;
    root=(CCMenu){.title=view("Customizer"),.rows=fake_rows,.end=fake_rows+2,.limit=fake_rows+2,.bottom=2};
    assert(add_voice_row(&root) && !add_voice_row(&root));
    assert(root.end-root.rows==3 && !strcmp(chars(&root.rows[1].label),"Voice"));
    assert(!strcmp(chars(&root.rows[2].label),"Exit Customizer"));
    CCMenu *before=*current(0);
    *current(0)=&root;
    root.index=1;
    root.rows[1].select();
    CCMenu *page=*current(0);
    assert(page==&voice_page.menu && page->parent==&root);
    page->index=1;
    page->rows[1].select();
    page=*current(0);
    assert(page==&helmet_page.menu);
    page->index=1;
    page->rows[1].select();
    assert(*current(0)==&root && editor_voice.voice==1 && editor_voice.effect==1);
    *current(0)=before;
    char written[320]={0};
    FILE *r=fopen(VOICE_RULES,"rb");
    assert(r && fread(written,1,sizeof written-1,r));
    fclose(r);
    assert(strstr(written,"player=obiwan\nload=chars/minifig/obiwan/") && strstr(written,"effect.player=Stormtrooper"));
    Voice saved;
    editor_voice=(Voice){1,1};
    assert(voice_save("vader.dat",editor_voice));
    saved=voice_load("vader.dat");
    assert(saved.voice==1 && saved.effect==1);
    }
    puts("Voice menu passed");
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
