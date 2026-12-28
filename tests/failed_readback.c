#include <windows.h>

// Only the test executable substitutes a failed second read for verification.
static BOOL read_fixture(HANDLE process, LPCVOID address, LPVOID data, SIZE_T size, SIZE_T *count) {
    static unsigned calls;
    if (++calls == 2)
        return FALSE;
    return ReadProcessMemory(process, address, data, size, count);
}

#define ReadProcessMemory read_fixture
#include "../src/game.c"
