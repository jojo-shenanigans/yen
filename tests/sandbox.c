#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
static volatile uint32_t *counters(void) {
    volatile uint32_t *p = VirtualAlloc(NULL, 8192, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (p) {
        p[0] = p[1022] = 314159265;
        volatile double *values = (volatile double *)(p + 32);
        values[0] = values[1] = 81927.125;
        p[16] = p[17] = p[18] = 172839465;
        p[2] = 17;
        p[1024] = 29;
        p[3] = p[1025] = 71;
    }
    return p;
}

static int precision(void) {
    volatile uint32_t *p = counters();
    if (!p)
        return 1;
    printf("%" PRIu32 " 0x%" PRIxPTR "\n", (uint32_t)GetCurrentProcessId(), (uintptr_t)p);
    fflush(stdout);
    int moved = 0, released = 0, refreshed = 0;
    for (int i = 0; i < 36000; i++) {
        Sleep(5);
        if (GetFileAttributesA("stop.fixture") != INVALID_FILE_ATTRIBUTES)
            return 0;
        p[1023]++;
        p[17] = p[16];
        if (!refreshed && GetFileAttributesA("refresh.fixture") != INVALID_FILE_ATTRIBUTES) {
            volatile double *values = (volatile double *)(p + 32);
            values[0] = values[1] = 36216.75;
            refreshed = 1;
            puts("refreshed");
            fflush(stdout);
        }
        if (!released) {
            p[1024] = GetFileAttributesA("shift.fixture") != INVALID_FILE_ATTRIBUTES ? 30 : 29;
            if (GetFileAttributesA("release.fixture") != INVALID_FILE_ATTRIBUTES) {
                if (!VirtualFree((void *)(p + 1024), 4096, MEM_DECOMMIT))
                    return 1;
                released = 1;
                puts("released");
                fflush(stdout);
            }
        }
        if (!moved && GetFileAttributesA("replace.fixture") != INVALID_FILE_ATTRIBUTES) {
            volatile uint32_t *next = counters();
            if (!next || !VirtualFree((void *)p, 0, MEM_RELEASE))
                return 1;
            p = next;
            moved = 1;
            printf("0x%" PRIxPTR "\n", (uintptr_t)p);
            fflush(stdout);
        }
    }
    return 1;
}
#endif
int main(int argc, char **argv) {
#ifdef _WIN32
    if (argc == 2 && !strcmp(argv[1], "profile")) {
        enum { words = 64 * 1024 * 1024 / 4 };
        volatile uint32_t *data =
            VirtualAlloc(NULL, words * 4, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (!data)
            return 1;
        for (size_t i = 0; i < words; i++)
            data[i] = i % 262144 == 0 ? 314159265 : (i % 64 == 1 ? 172839465 : 0);
        printf("%" PRIu32 "\n", (uint32_t)GetCurrentProcessId());
        fflush(stdout);
        for (int i = 0; i < 3600; i++) {
            if (GetFileAttributesA("stop.fixture") != INVALID_FILE_ATTRIBUTES)
                return 0;
            Sleep(50);
        }
        return 1;
    }
    if (argc == 2 && !strcmp(argv[1], "precision"))
        return precision();
#endif
    unsigned char data[512] = {0};
    uint32_t stats[] = {100, 100, 1234, 500, 8, 1, UINT32_MAX, 0x80000000};
    float position[] = {1.25f, -2.5f, 0.5f};
    memcpy(data + 256, stats, sizeof stats);
    memcpy(data + 288, position, sizeof position);
    memcpy(data + 304, "\xde\xad\xbe\xef", 4);
#ifdef _WIN32
    if (argc == 2 && !strcmp(argv[1], "live")) {
        volatile uint32_t *temporary =
            VirtualAlloc(NULL, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (!temporary)
            return 1;
        temporary[0] = 100;
        temporary[1] = 176402833;
        printf("%" PRIu32 " 0x%" PRIxPTR "\n", (uint32_t)GetCurrentProcessId(), (uintptr_t)data);
        fflush(stdout);
        int damaged = 0;
        for (int i = 0; i < 3600; i++) {
            Sleep(50);
            if (GetFileAttributesA("stop.fixture") != INVALID_FILE_ATTRIBUTES)
                break;
            if (damaged && *(volatile unsigned char *)(data + 256) == 90 &&
                GetFileAttributesA("overwrite.fixture") != INVALID_FILE_ATTRIBUTES) {
                *(volatile unsigned char *)(data + 256) = 42;
                HANDLE ack = CreateFileA("overwrite.done", GENERIC_WRITE, FILE_SHARE_DELETE, NULL,
                                         CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
                if (ack == INVALID_HANDLE_VALUE)
                    return 1;
                CloseHandle(ack);
            }
            if (damaged == 1 && GetFileAttributesA("spend.fixture") != INVALID_FILE_ATTRIBUTES) {
                *(volatile unsigned char *)(data + 256) = 70;
                damaged = 2;
            }
            if (!damaged && GetFileAttributesA("damage.fixture") != INVALID_FILE_ATTRIBUTES) {
                if (!VirtualFree((void *)temporary, 4096, MEM_DECOMMIT))
                    return 1;
                *(volatile unsigned char *)(data + 256) = 75;
                damaged = 1;
            }
        }
        return 0;
    }
#endif
    (void)argv;
    if (argc != 1)
        return 2;
    const char *files[] = {"initial.bin", "damaged.bin", "healed.bin", "inventory-changed.bin",
                           "reset.bin"};
    for (int i = 0; i < 5; i++) {
        data[256] = i == 1 ? 75 : 100;
        data[272] = i == 3 ? 9 : 8;
#ifdef _WIN32
        HANDLE file =
            CreateFileA(files[i], GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE)
            return 1;
        DWORD written = 0;
        BOOL ok = WriteFile(file, data, sizeof data, &written, NULL);
        if (!CloseHandle(file) || !ok || written != sizeof data)
            return 1;
#else
        FILE *f = fopen(files[i], "wbx");
        if (!f)
            return 1;
        size_t n = fwrite(data, 1, sizeof data, f);
        if (fclose(f) || n != sizeof data)
            return 1;
#endif
    }
    return 0;
}
