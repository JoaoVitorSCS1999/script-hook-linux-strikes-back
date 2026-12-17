// Minimal debuglog for build compatibility
#include <windows.h>
#include <stdio.h>
#include <psapi.h>

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
    (void)self; (void)reason; (void)reserved;
    return TRUE;
}
