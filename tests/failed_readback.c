#include <inttypes.h>
#include <stdio.h>
#include <windows.h>

// Only this test executable instruments the real Win32 calls. The harness owns stderr.
static HANDLE writer;
static unsigned reads;
static BOOL attempted;

static BOOL active(const char *name) { return GetFileAttributesA(name) != INVALID_FILE_ATTRIBUTES; }

static HANDLE open_fixture(DWORD rights, BOOL inherit, DWORD pid) {
    if (reads == 2 && active("deny-followup.fixture")) {
        SetLastError(ERROR_ACCESS_DENIED);
        return NULL;
    }
    HANDLE process = OpenProcess(rights, inherit, pid);
    if (rights & (PROCESS_VM_WRITE | PROCESS_VM_OPERATION)) {
        fputs("write-access\n", stderr);
        writer = process;
    } else if (writer)
        fputs("writer-still-open\n", stderr);
    return process;
}

static BOOL close_fixture(HANDLE handle) {
    BOOL ok = CloseHandle(handle);
    if (ok && writer == handle)
        writer = NULL;
    return ok;
}

static BOOL write_fixture(HANDLE process, LPVOID address, LPCVOID data, SIZE_T size,
                          SIZE_T *count) {
    fprintf(stderr, "write-call:%" PRIxPTR ":%" PRIuPTR "\n", (uintptr_t)address, (uintptr_t)size);
    attempted = TRUE;
    if (active("partial.fixture") && size == 4) {
        WriteProcessMemory(process, address, data, 2, count);
        return FALSE;
    }
    return WriteProcessMemory(process, address, data, size, count);
}

// Wait for the sandbox acknowledgment rather than guessing when it will update.
static BOOL overwrite(void) {
    HANDLE signal = CreateFileA("overwrite.fixture", GENERIC_WRITE, 0, NULL, CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL, NULL);
    if (signal == INVALID_HANDLE_VALUE)
        return FALSE;
    CloseHandle(signal);
    ULONGLONG start = GetTickCount64();
    while (!active("overwrite.done")) {
        if (GetTickCount64() - start >= 5000)
            return FALSE;
        Sleep(5);
    }
    return TRUE;
}

static BOOL read_fixture(HANDLE process, LPCVOID address, LPVOID data, SIZE_T size, SIZE_T *count) {
    reads++;
    if (attempted && !writer && active("fail-group.fixture"))
        return FALSE;
    if (attempted && active("fail-verify.fixture"))
        return FALSE;
    if (active("fail-sample.fixture") || (reads == 3 && active("fail-followup.fixture")))
        return FALSE;
    if (((reads == 3 && active("early.fixture")) || (reads == 4 && active("delayed.fixture"))) &&
        !overwrite())
        return FALSE;
    return ReadProcessMemory(process, address, data, size, count);
}

static PHANDLER_ROUTINE control;
static BOOL control_fixture(PHANDLER_ROUTINE handler, BOOL add) {
    control = add ? handler : NULL;
    return SetConsoleCtrlHandler(handler, add);
}

static void sleep_fixture(DWORD delay) {
    if (active("cancel.fixture") && control) {
        control(CTRL_C_EVENT);
        return;
    }
    Sleep(active("gap.fixture") ? delay + 300 : delay);
}

#define Sleep sleep_fixture
#define SetConsoleCtrlHandler control_fixture
#define OpenProcess open_fixture
#define CloseHandle close_fixture
#define ReadProcessMemory read_fixture
#define WriteProcessMemory write_fixture
#include "../src/game.c"
