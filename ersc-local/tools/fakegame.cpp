// Processo de teste: finge ser o eldenring.exe, carrega a DLL e espera. Nao e distribuido.
#include <windows.h>
#include <cstdio>
int main(int argc, char** argv) {
    const char* dll = argc > 1 ? argv[1] : "erlocal.dll";
    int secs = argc > 2 ? atoi(argv[2]) : 8;
    HMODULE h = LoadLibraryA(dll);
    printf("LoadLibrary(%s) -> %p\n", dll, (void*)h);
    if (!h) return 1;
    Sleep(secs * 1000);
    return 0;
}
