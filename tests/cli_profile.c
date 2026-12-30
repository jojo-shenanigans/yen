#include "../src/storage.h"
#include <inttypes.h>
#include <windows.h>

static LONGLONG fetch_ticks, store_ticks;

static LONGLONG ticks(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}

static int timed_fetch(const char *path, State *state) {
    LONGLONG start = ticks();
    int status = yen_fetch(path, state);
    fetch_ticks += ticks() - start;
    return status;
}

static int timed_store(const char *path, State *state, bool replace) {
    LONGLONG start = ticks();
    int status = yen_store(path, state, replace);
    store_ticks += ticks() - start;
    return status;
}

static int cli_main(int, char **);
#define main cli_main
#define yen_fetch timed_fetch
#define yen_store timed_store
#include "../src/main.c"
#undef main

static uint64_t unix_ticks(FILETIME time) {
    return (((uint64_t)time.dwHighDateTime << 32) | time.dwLowDateTime) -
           UINT64_C(116444736000000000);
}

int main(int argc, char **argv) {
    FILETIME entry, created, exited, kernel, user;
    GetSystemTimePreciseAsFileTime(&entry);
    LONGLONG start = ticks();
    int status = cli_main(argc, argv);
    LONGLONG elapsed = ticks() - start;
    if (status == OK && GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user))
        fprintf(stderr, "cli-profile %" PRIu64 " %" PRIu64 " %" PRId64 " %" PRId64 " %" PRId64 "\n",
                unix_ticks(created), unix_ticks(entry), elapsed, fetch_ticks, store_ticks);
    return status;
}
