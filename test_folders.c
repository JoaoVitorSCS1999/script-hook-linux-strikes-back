/* Run under Wine in an empty temporary directory with a copy of the
 * patched CharacterCustomizer.dll. No game or ScriptHook is loaded. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include "pad/folders.h"

static void write_file(const char *stem) {
    char path[MAX_PATH];
    snprintf(path,sizeof path,ROOT "%s.dat",stem);
    FILE *out=fopen(path,"wb");
    assert(out);
    fputs(stem,out);
    fclose(out);
}
static void pick(int mode,const char *label) {
    CCMenu *m=*current(mode);
    for (CCRow *r=m->rows;r!=m->end;++r) {
        if (!strcmp(chars(&r->label),label)) {
            m->index=r-m->rows;
            r->select();
            return;
        }
    }
    assert(0);
}
static void expect(const char *path, const char *contents) {
    char buf[MAX_PATH];
    FILE *in=fopen(path,"rb");
    assert(in && fgets(buf,sizeof buf,in));
    assert(!strncmp(buf,contents,strlen(contents)));
    fclose(in);
}
static int mode;
static int loaded=-1;
static void capture(SaberColors color,int play,int blades) { assert(mode==play && blades==2*mode); loaded=color.left; assert(color.right==3*mode); }
static void load_stub(void) {
    CCMenu *native=(CCMenu *)(custom_base+(mode ? 0x35200 : 0x350b0));
    char *stem=chars(&native->rows[native->index].label);
    assert(!strcmp(stem,"A/Long nested folder/Luke"));
}
int main(void) {
    assert(CreateDirectoryA("scripts",NULL));
    BYTE *base=(BYTE *)LoadLibraryExA("CharacterCustomizer.dll",NULL,DONT_RESOLVE_DLL_REFERENCES);
    on_character_loaded=capture;
    assert(base && install_folders(base));
    assert(!install_folders(base));
    DWORD old;
    assert(VirtualProtect(base+0x5000,0x15000,PAGE_EXECUTE_READWRITE,&old));
    base[0xb880]=base[0x58c0]=0xc3;
    for (mode=0;mode<2;mode++) {
        CCMenu parent={0};
        *current(mode)=&parent;
        ((void (*)(void))(base+(mode ? 0x1e190 : 0x1d0d0)))();
        CCMenu *empty=*current(mode);
        assert(empty!=&parent && empty->end==empty->rows+1 && !empty->rows->select);
        /* Run native Select from the indexed row lookup through the null
         * callback check. Return before the unrelated Back key polling. */
        BYTE *select=base+(mode ? 0x625f : 0xc0f8);
        select[0x18]=0xc3;
        for (int press=0;press<2;press++) {
            __asm__ volatile("call *%0" :: "r"(select), "S"(empty)
                             : "rax","rcx","rdx","cc","memory");
            assert(*current(mode)==empty && empty->parent==&parent && empty->index==0);
        }
        *current(mode)=empty->parent;
    }
    assert(CreateDirectoryA(ROOT "A",NULL));
    assert(CreateDirectoryA(ROOT "A/Long nested folder",NULL));
    write_file("Luke");
    write_file("A/Luke");
    write_file("A/Long nested folder/Luke");
    for (mode=0;mode<2;mode++) {
        BYTE *stub=base+(mode ? 0x195c0 : 0x18ae0);
        assert(MH_CreateHook(stub,load_stub,NULL)==MH_OK);
        assert(MH_EnableHook(stub)==MH_OK);
        CCMenu parent={0};
        *current(mode)=&parent;
        ((void (*)(void))(base+(mode ? 0x1e190 : 0x1d0d0)))();
        CCMenu *root=*current(mode);
        assert(root->parent==&parent && root->end-root->rows==2);
        pick(mode,"A/");
        assert((*current(mode))->parent==root);
        pick(mode,"Long nested folder/");
        if (mode) {
            FILE *f=fopen(ROOT "A/Long nested folder/Luke.dat","wb");
            assert(f);
            fputs("\"Chars/Minifig/AsajjVentress/AsajjVentress.prefab_baked\", ",f);
            fclose(f);
            f=fopen(ROOT "A/Long nested folder/Luke.saber","wb");
            assert(f);
            fputs("Yellow,Purple",f);
            fclose(f);
        }
        pick(mode,"Luke");
        assert(loaded==(mode?4:0));
        *current(mode)=(*current(mode))->parent;
        pick(mode,"Long nested folder/");
        discard(roots[mode]);
    }
    assert(save_copy("Luke",write_file));
    assert(save_copy("Luke",write_file));
    assert(!save_copy("../escape",write_file));
    expect(ROOT "Luke.dat","Luke");
    expect(ROOT "A/Luke.dat","A/Luke");
    expect(ROOT "A/Long nested folder/Luke.dat","\"Chars/Minifig/AsajjVentress/AsajjVentress.prefab_baked\", ");
    expect(ROOT "A/Long nested folder/Luke (2).dat","A/Long nested folder/~cc-");
    expect(ROOT "A/Long nested folder/Luke (3).dat","A/Long nested folder/~cc-");
    editor_color=(SaberColors){0,6};
    assert(save_copy("Pair",write_file));
    expect(ROOT "A/Long nested folder/Pair.saber","Default,White");
    SaberColors pair=saved_color(ROOT "A/Long nested folder/Pair.dat");
    assert(!pair.left && pair.right==6);
    puts("Folder navigation, load dispatch and save isolation passed");
}
