/* oodl.exe <oo2core dll> <file>...: rewrite each file of "OODL" chunks as <file>.raw */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef long long (*dec_fn)(const void *, long long, void *, long long, int, int, int, void *, long long,
                            void *, void *, void *, long long, int);
int main(int argc, char **argv) {
    HMODULE m = LoadLibraryA(argv[1]);
    dec_fn dec = m ? (dec_fn)(void *)GetProcAddress(m, "OodleLZ_Decompress") : NULL;
    if (!dec) return 1;
    for (int a = 2; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb");
        static unsigned char in[1 << 20], out[1 << 16];
        char name[1024];
        snprintf(name, sizeof name, "%s.raw", argv[a]);
        FILE *o = fopen(name, "wb");
        unsigned char h[12];
        while (fread(h, 1, 12, f) == 12 && !memcmp(h, "OODL", 4)) {
            unsigned z = *(unsigned *)(h + 4), u = *(unsigned *)(h + 8);
            if (z > sizeof in || u > sizeof out || fread(in, 1, z, f) != z) return 2;
            if (z == u) fwrite(in, 1, u, o);
            else if (dec(in, z, out, u, 1, 0, 0, NULL, 0, NULL, NULL, NULL, 0, 3) != u) return 3;
            else fwrite(out, 1, u, o);
        }
        fclose(f); fclose(o);
    }
    return 0;
}
