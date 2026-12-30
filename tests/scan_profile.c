#include "../src/storage.h"
#include <inttypes.h>
#include <windows.h>

static uint64_t queries, reads, bytes;
static LONGLONG query_ticks, read_ticks, batch_ticks, batch_start;

static LONGLONG ticks(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}

// Time local work between reads without sampling every candidate.
static void finish_batch(LONGLONG end) {
    if (batch_start)
        batch_ticks += end - batch_start;
    batch_start = 0;
}

static BOOL exit_profile(HANDLE process, DWORD *code) {
    finish_batch(ticks());
    return GetExitCodeProcess(process, code);
}

static SIZE_T query_profile(HANDLE process, LPCVOID address, MEMORY_BASIC_INFORMATION *info,
                            SIZE_T size) {
    LONGLONG start = ticks();
    SIZE_T result = VirtualQueryEx(process, address, info, size);
    DWORD error = GetLastError();
    query_ticks += ticks() - start;
    finish_batch(start);
    queries++;
    SetLastError(error);
    return result;
}

static BOOL read_profile(HANDLE process, LPCVOID address, LPVOID data, SIZE_T size, SIZE_T *got) {
    LONGLONG start = ticks();
    BOOL result = ReadProcessMemory(process, address, data, size, got);
    DWORD error = GetLastError();
    LONGLONG end = ticks();
    finish_batch(start);
    batch_start = end;
    read_ticks += end - start;
    reads++;
    if (result)
        bytes += *got;
    SetLastError(error);
    return result;
}

static int game_profile(const char *, uint64_t, Query *, const State *, State *, void *);
#define GetExitCodeProcess exit_profile
#define VirtualQueryEx query_profile
#define ReadProcessMemory read_profile
#define yen_game game_profile
#include "../src/game.c"
#undef yen_game

int yen_game(const char *name, uint64_t pid, Query *q, const State *old, State *next, void *ctx) {
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    queries = reads = bytes = 0;
    query_ticks = read_ticks = batch_ticks = batch_start = 0;
    LONGLONG start = ticks();
    int status = game_profile(name, pid, q, old, next, ctx);
    LONGLONG elapsed = ticks() - start;
    if (status == OK)
        fprintf(stderr,
                "scan-profile %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRId64 " %" PRId64 " %" PRId64
                " %" PRId64 " %" PRId64 "\n",
                queries, reads, bytes, query_ticks, read_ticks, batch_ticks, elapsed,
                frequency.QuadPart);
    return status;
}
