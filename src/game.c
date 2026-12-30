#include "storage.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>

#include <tlhelp32.h>

enum { CHUNK = 1048576 };
typedef struct {
    State *state;
    size_t capacity, width;
    uint64_t base, allocation;
    bool (*cancel)(void *);
    void *context;
} Batch;

static bool cancelled(void *ctx) {
    Batch *batch = ctx;
    return batch->cancel && batch->cancel(batch->context);
}

static bool append(void *ctx, size_t index, const byte *data) {
    Batch *batch = ctx;
    Candidates *set = &batch->state->set;
    if (set->count == batch->capacity) {
        if (batch->capacity >= GAME_MAX)
            return false;
        size_t capacity = batch->capacity ? batch->capacity * 2 : 256;
        byte *index_data = realloc(set->bits, capacity * sizeof(Location));
        if (!index_data)
            return false;
        set->bits = index_data;
        byte *values = realloc(set->values, capacity * batch->width);
        if (!values)
            return false;
        set->values = values;
        batch->capacity = capacity;
    }
    Location *locations = (Location *)set->bits;
    locations[set->count] = (Location){batch->base + index, batch->allocation};
    memcpy(set->values + set->count * batch->width, data, batch->width);
    set->count++;
    return true;
}

static int open_game(const char *name, uint64_t pid, Identity *identity, bool write, HANDLE *out) {
    wchar_t exe[MAX_PATH], path[32768];
    size_t length = strlen(name);
    if (length <= 4 || pid > UINT32_MAX || strpbrk(name, "/\\:") ||
        _stricmp(name + length - 4, ".exe") ||
        !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, -1, exe, MAX_PATH))
        return ARGS;
    HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (list == INVALID_HANDLE_VALUE)
        return UNAVAILABLE;
    DWORD found = 0;
    PROCESSENTRY32W entry = {0};
    entry.dwSize = sizeof entry;
    for (BOOL ok = Process32FirstW(list, &entry); ok; ok = Process32NextW(list, &entry)) {
        if ((pid && entry.th32ProcessID != pid) || _wcsicmp(exe, entry.szExeFile))
            continue;
        if (found) {
            CloseHandle(list);
            return AMBIGUOUS;
        }
        found = entry.th32ProcessID;
    }
    DWORD last = GetLastError();
    CloseHandle(list);
    if (!found || last != ERROR_NO_MORE_FILES || found == GetCurrentProcessId())
        return UNAVAILABLE;
    if (identity->pid && identity->pid != found)
        return STALE;
    DWORD rights = PROCESS_QUERY_INFORMATION | PROCESS_VM_READ;
    if (write)
        rights |= PROCESS_VM_WRITE | PROCESS_VM_OPERATION;
    HANDLE process = OpenProcess(rights, FALSE, found);
    if (!process)
        return GetLastError() == ERROR_ACCESS_DENIED ? DENIED : UNAVAILABLE;
    *out = process;
    FILETIME creation, exit_time, kernel, user;
    DWORD n = 32768;
    if (!QueryFullProcessImageNameW(process, 0, path, &n) ||
        !GetProcessTimes(process, &creation, &exit_time, &kernel, &user))
        return UNAVAILABLE;
    const wchar_t *file = wcsrchr(path, L'\\');
    if (!file || _wcsicmp(exe, file + 1))
        return STALE;
    uint64_t birth = ((uint64_t)creation.dwHighDateTime << 32) | creation.dwLowDateTime;
    uint64_t image = yen_hash((const byte *)path, n * sizeof(wchar_t));
    if (!birth)
        return UNSUPPORTED;
    if (identity->pid && (birth != identity->birth || image != identity->base))
        return STALE;
    *identity = (Identity){found, image, 0, birth};
    return OK;
}

static bool eligible(const MEMORY_BASIC_INFORMATION *info) {
    return info->State == MEM_COMMIT && info->Type == MEM_PRIVATE &&
           info->Protect == PAGE_READWRITE &&
           !(info->AllocationProtect &
             (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}

static bool covers(const MEMORY_BASIC_INFORMATION *info, Location loc, size_t size) {
    uintptr_t start = (uintptr_t)info->BaseAddress;
    return eligible(info) && loc.allocation == (uintptr_t)info->AllocationBase &&
           loc.address >= start && size <= info->RegionSize &&
           loc.address - start <= info->RegionSize - size;
}

static int check_context(HANDLE process, Location loc, const Context *guard) {
    uint64_t address;
    if (!yen_relative(loc, guard->relative, &address))
        return OFFSET;
    MEMORY_BASIC_INFORMATION info;
    const void *p = (const void *)(uintptr_t)address;
    if (!VirtualQueryEx(process, p, &info, sizeof info) ||
        !covers(&info, (Location){address, loc.allocation}, 4))
        return STALE;
    uint32_t observed;
    SIZE_T n = 0;
    if (!ReadProcessMemory(process, p, &observed, sizeof observed, &n) || n != sizeof observed)
        return INCOMPLETE;
    return observed == guard->expected ? OK : MISMATCH;
}
#endif

int yen_game_context(const char *name, uint64_t pid, State *state, Context guard) {
#ifdef _WIN32
    Header *h = &state->h;
    if ((h->version != 2 && h->version != 3) || !yen_context_type(h) ||
        !yen_valid_delta(guard.relative))
        return UNSUPPORTED;
    if (h->count != state->set.count || !h->count)
        return SESSION;
    if (h->count > CONTEXT_MAX)
        return LIMIT;
    Identity identity = h->id;
    HANDLE process = NULL;
    int e = open_game(name, pid, &identity, false, &process);
    Location *locations = (Location *)state->set.bits;
    size_t selected = SIZE_MAX;
    for (size_t i = 0; !e && i < state->set.count; i++) {
        Location loc = locations[i];
        const void *p = (const void *)(uintptr_t)loc.address;
        MEMORY_BASIC_INFORMATION info;
        if (!VirtualQueryEx(process, p, &info, sizeof info) || !covers(&info, loc, 4)) {
            e = STALE;
            break;
        }
        int match = check_context(process, loc, &guard);
        if (match == MISMATCH)
            continue;
        if (match) {
            e = match;
            break;
        }
        if (selected != SIZE_MAX) {
            e = AMBIGUOUS;
            break;
        }
        uint32_t value;
        SIZE_T n = 0;
        if (!ReadProcessMemory(process, p, &value, sizeof value, &n) || n != sizeof value)
            e = INCOMPLETE;
        else if (memcmp(&value, state->set.values + 4 * i, 4))
            e = MISMATCH;
        selected = i;
    }
    if (process)
        CloseHandle(process);
    if (e)
        return e;
    if (selected == SIZE_MAX)
        return MISMATCH;
    locations[0] = locations[selected];
    memmove(state->set.values, state->set.values + 4 * selected, 4);
    state->set.count = 1;
    h->count = h->size = h->end = 1;
    h->updated = (uint64_t)time(NULL);
    h->hash = yen_expired_total(h);
    h->version = 4;
    state->guard = guard;
    return OK;
#else
    (void)name;
    (void)pid;
    (void)state;
    (void)guard;
    return UNSUPPORTED;
#endif
}

#ifdef _WIN32
static int initial(HANDLE process, Query q, Batch *batch, byte *buffer) {
    SYSTEM_INFO system;
    GetSystemInfo(&system);
    uintptr_t cursor = (uintptr_t)system.lpMinimumApplicationAddress;
    uintptr_t end = (uintptr_t)system.lpMaximumApplicationAddress;
    q.cancel = cancelled;
    while (cursor < end) {
        MEMORY_BASIC_INFORMATION info;
        if (cancelled(batch))
            return TIMEOUT;
        if (!VirtualQueryEx(process, (void *)cursor, &info, sizeof info)) {
            if (GetLastError() == ERROR_INVALID_PARAMETER)
                break;
            return INCOMPLETE;
        }
        uintptr_t base = (uintptr_t)info.BaseAddress;
        if (info.RegionSize > UINTPTR_MAX - base || base + info.RegionSize <= cursor)
            return INCOMPLETE;
        cursor = base + info.RegionSize;
        if (!eligible(&info))
            continue;
        batch->allocation = (uintptr_t)info.AllocationBase;
        for (size_t offset = 0; offset < info.RegionSize;) {
            size_t remaining = info.RegionSize - offset;
            size_t size = remaining > CHUNK ? CHUNK : remaining;
            if (batch->state->candidate_limit) {
                size_t left = batch->state->candidate_limit - batch->state->set.count;
                if (size > left * q.width)
                    size = left * q.width;
            }
            batch->base = base + offset;
            SIZE_T got = 0;
            if (!ReadProcessMemory(process, (const void *)(uintptr_t)batch->base, buffer, size,
                                   &got) ||
                got != size)
                return INCOMPLETE;
            q.start = 0;
            q.end = size;
            Candidates hits = {0};
            if (!yen_scan(&q, (Buffer){buffer, size}, NULL, &hits, append, batch))
                return cancelled(batch) ? TIMEOUT : LIMIT;
            if (batch->state->candidate_limit &&
                batch->state->set.count == batch->state->candidate_limit)
                return OK;
            if (size == remaining)
                break;
            // Leave incomplete fields for the next chunk when scanning unaligned values.
            offset += size - (q.width - q.step);
        }
    }
    return OK;
}

static size_t refine_span(const Location *locations, size_t count, size_t width, size_t available) {
    size_t limit = (available < CHUNK ? available : CHUNK) - width;
    uint64_t start = locations[0].address;
    if (count == 1 || locations[1].address - start > limit)
        return width;

    // Trim the unused tail without walking dense candidates twice or adding remote calls.
    size_t low = 2, high = count;
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        if (locations[mid].address - start <= limit)
            low = mid + 1;
        else
            high = mid;
    }
    return (size_t)(locations[low - 1].address - start) + width;
}

static int narrow(HANDLE process, const Query *q, const State *old, Batch *batch, byte *buffer) {
    const Location *locations = (const Location *)old->set.bits;
    uint64_t end = 0;
    for (size_t i = 0; i < old->set.count; i++) {
        Location loc = locations[i];
        if (!(i % 4096) && cancelled(batch))
            return TIMEOUT;
        if (loc.address + q->width > end || loc.allocation != batch->allocation) {
            MEMORY_BASIC_INFORMATION info;
            const void *address = (const void *)(uintptr_t)loc.address;
            if (!VirtualQueryEx(process, address, &info, sizeof info))
                return INCOMPLETE;
            // A live game may release one allocation while unrelated candidates remain valid.
            if (!covers(&info, loc, q->width)) {
                batch->state->invalidated_candidates++;
                continue;
            }
            size_t available = info.RegionSize - (loc.address - (uintptr_t)info.BaseAddress);
            size_t size = refine_span(locations + i, old->set.count - i, q->width, available);
            SIZE_T got = 0;
            if (!ReadProcessMemory(process, address, buffer, size, &got) || got != size)
                return INCOMPLETE;
            batch->base = loc.address;
            batch->allocation = loc.allocation;
            end = loc.address + size;
        }
        size_t index = loc.address - batch->base;
        if (yen_compare(q, buffer + index, old->set.values + i * q->width) &&
            !append(batch, index, buffer + index))
            return LIMIT;
    }
    return OK;
}
#endif

static int scan_game(const char *name, uint64_t pid, Query *q, const State *old, State *next,
                     const Identity *expected, void *ctx) {
#ifdef _WIN32
    Identity identity = expected ? *expected : (Identity){0};
    if (old)
        identity = old->h.id;
    HANDLE process = NULL;
    int e = open_game(name, pid, &identity, false, &process);
    if (!e) {
        byte *buffer = malloc(CHUNK);
        Batch batch = {next, 0, q->width, 0, 0, q->cancel, ctx};
        if (!buffer)
            e = LIMIT;
        else
            e = old ? narrow(process, q, old, &batch, buffer)
                    : initial(process, *q, &batch, buffer);
        free(buffer);
        DWORD code;
        if (!GetExitCodeProcess(process, &code) || code != STILL_ACTIVE)
            e = UNAVAILABLE;
    }
    if (process)
        CloseHandle(process);
    if (e)
        return e;
    uint64_t stamp = (uint64_t)time(NULL), count = next->set.count;
    uint64_t expired = (old ? yen_expired_total(&old->h) : 0) + next->invalidated_candidates;
    next->h = (Header){3,        old ? old->h.created : stamp,
                       stamp,    expired,
                       count,    (uint64_t)(q->type - yen_types),
                       q->width, 0,
                       count,    q->step,
                       0,        q->op,
                       count,    identity};
    return OK;
#else
    (void)name;
    (void)pid;
    (void)q;
    (void)old;
    (void)next;
    (void)expected;
    (void)ctx;
    return UNSUPPORTED;
#endif
}

int yen_game(const char *name, uint64_t pid, Query *q, const State *old, State *next, void *ctx) {
    return scan_game(name, pid, q, old, next, NULL, ctx);
}

int yen_restart_game(const char *name, const Identity *expected, Query *q, State *next, void *ctx) {
    if (!expected || !expected->pid || !expected->birth)
        return STALE;
    return scan_game(name, expected->pid, q, NULL, next, expected, ctx);
}

#ifdef _WIN32
static volatile LONG interrupted;

static BOOL WINAPI interrupt_watch(DWORD event) {
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT)
        return FALSE;
    InterlockedExchange(&interrupted, 1);
    return TRUE;
}

static size_t finish_sample(Observation *o, uint64_t start, size_t next, size_t due, size_t last) {
    // Skip missed slots instead of counting bursts of catch-up reads as evidence.
    o->elapsed = GetTickCount64() - start;
    size_t slot = o->elapsed >= o->duration ? last : (size_t)o->elapsed / o->interval;
    // A late final read can miss a full interval even after slot is capped.
    size_t skipped = slot - next;
    if (!skipped && o->elapsed - due >= o->interval)
        skipped = 1;
    o->gaps += skipped;
    o->samples++;
    return slot;
}

static int sample_window(HANDLE process, Location loc, const Query *q, const byte *expected,
                         Observation *o) {
    const void *address = (const void *)(uintptr_t)loc.address;
    const uint64_t start = GetTickCount64();
    const size_t last = (o->duration + o->interval - 1) / o->interval;
    size_t next = 0;
    byte previous[8] = {0};
    uint64_t stable_since = 0;
    for (;;) {
        size_t due = next == last ? o->duration : next * o->interval;
        o->elapsed = GetTickCount64() - start;
        if (InterlockedCompareExchange(&interrupted, 0, 0)) {
            o->outcome = "cancelled";
            return OK;
        }
        if (o->elapsed < due) {
            Sleep((DWORD)(due - o->elapsed));
            continue;
        }
        MEMORY_BASIC_INFORMATION info;
        if (!VirtualQueryEx(process, address, &info, sizeof info))
            return UNAVAILABLE;
        if (!covers(&info, loc, q->width))
            return STALE;
        byte value[8];
        SIZE_T got = 0;
        if (!ReadProcessMemory(process, address, value, q->width, &got) || got != q->width)
            return INCOMPLETE;
        if (!yen_format(q, value, o->observed))
            return CORRUPT;

        size_t slot = finish_sample(o, start, next, due, last);
        bool skipped = slot != next || o->elapsed - due >= o->interval;
        if (InterlockedCompareExchange(&interrupted, 0, 0)) {
            o->outcome = "cancelled";
            return OK;
        }
        bool matched;
        if (o->stable_for) {
            if (o->samples == 1 || skipped || !yen_compare(q, value, previous))
                stable_since = o->elapsed;
            memcpy(previous, value, q->width);
            matched = o->elapsed - stable_since >= o->stable_for;
        } else {
            matched = yen_compare(q, value, expected);
        }
        if (matched) {
            o->outcome = o->waiting ? "matched" : "changed";
            return OK;
        }
        if (slot == last) {
            o->outcome = o->gaps ? "inconclusive" : o->waiting ? "timeout" : "unchanged_in_window";
            return OK;
        }
        next = slot + 1;
    }
}
#endif

int yen_game_observe(const char *name, uint64_t pid, const State *state, const Query *q,
                     const byte *expected, Observation *o) {
#ifdef _WIN32
    if (state->h.version < 2 || state->set.count != 1 || !q->width || q->width > 8)
        return AMBIGUOUS;
    Identity identity = state->h.id;
    HANDLE process = NULL;
    int e = open_game(name, pid, &identity, false, &process);
    if (!e) {
        Location loc;
        memcpy(&loc, state->set.bits, sizeof loc);
        InterlockedExchange(&interrupted, 0);
        if (!SetConsoleCtrlHandler(interrupt_watch, TRUE))
            e = UNAVAILABLE;
        else {
            e = sample_window(process, loc, q, expected, o);
            SetConsoleCtrlHandler(interrupt_watch, FALSE);
        }
    }
    if (process)
        CloseHandle(process);
    return e;
#else
    (void)name;
    (void)pid;
    (void)state;
    (void)q;
    (void)expected;
    (void)o;
    return UNSUPPORTED;
#endif
}

#ifdef _WIN32
static int check_field(HANDLE process, const State *state, Location loc, const Pattern *expected) {
    const void *address = (const void *)(uintptr_t)loc.address;
    MEMORY_BASIC_INFORMATION info;
    if (!VirtualQueryEx(process, address, &info, sizeof info) ||
        !covers(&info, loc, expected->size))
        return STALE;
    if (state->h.version == 4) {
        int e = check_context(process, loc, &state->guard);
        if (e)
            return e;
    }
    byte value[8];
    SIZE_T n = 0;
    if (!ReadProcessMemory(process, address, value, expected->size, &n) || n != expected->size)
        return UNAVAILABLE;
    return memcmp(value, expected->data, n) ? MISMATCH : OK;
}
#endif

int yen_game_edit(const char *name, uint64_t pid, const State *state, const Pattern *expected,
                  const Pattern *replacement, bool dry, bool restore, EditReceipt *receipt) {
    *receipt = (EditReceipt){0};
    const Header *h = &state->h;
    if (h->count != 1 || state->set.count != 1)
        return AMBIGUOUS;
    if (h->version < 2 || h->version > 4 || !h->id.pid || !h->id.birth || h->big || h->type >= 10 ||
        h->width != yen_types[h->type].size || h->width > 8 || h->width != expected->size ||
        h->width != replacement->size ||
        (h->version == 4 && (!yen_context_type(h) || !yen_valid_delta(state->guard.relative))))
        return CORRUPT;
    if (memcmp(state->set.values, restore ? replacement->data : expected->data, h->width))
        return MISMATCH;
#ifdef _WIN32
    Identity identity = h->id;
    HANDLE process = NULL;
    int e = open_game(name, pid, &identity, !dry, &process);
    if (!e) {
        Location loc;
        memcpy(&loc, state->set.bits, sizeof loc);
        e = check_field(process, state, loc, expected);
        if (!e && !dry) {
            // One attempt only. A short transfer or failed verification may leave changed bytes.
            receipt->attempted = true;
            SIZE_T written = 0;
            BOOL ok = WriteProcessMemory(process, (void *)(uintptr_t)loc.address, replacement->data,
                                         h->width, &written);
            receipt->reported = written;
            if (!ok || written != h->width)
                e = INCOMPLETE;
            else if (check_field(process, state, loc, replacement))
                e = VERIFY;
        }
    }
    if (process)
        CloseHandle(process);
    return e;
#else
    (void)name;
    (void)pid;
    (void)dry;
    return UNSUPPORTED;
#endif
}

#ifdef _WIN32
static int sample_group(HANDLE process, const State *group, const Pattern *replacement,
                        Propagation *report, uint64_t start) {
    Observation *o = &report->window;
    const Location *locations = (const Location *)group->set.bits;
    size_t last = (o->duration + o->interval - 1) / o->interval;
    for (size_t next = 0; next <= last;) {
        size_t due = next == last ? o->duration : next * o->interval;
        uint64_t elapsed = GetTickCount64() - start;
        if (InterlockedCompareExchange(&interrupted, 0, 0)) {
            o->outcome = "cancelled";
            return OK;
        }
        if (elapsed < due) {
            Sleep((DWORD)(due - elapsed));
            continue;
        }
        // Commit only full rounds so every candidate has the same sample count.
        bool matches[PROPAGATION_MAX];
        for (size_t i = 0; i < group->set.count; i++) {
            int e = check_field(process, group, locations[i], replacement);
            if (e && e != MISMATCH)
                return e;
            matches[i] = !e;
        }
        next = finish_sample(o, start, next, due, last) + 1;
        for (size_t i = 0; i < group->set.count; i++) {
            if (matches[i] && !report->seen[i])
                report->first_ms[i] = o->elapsed;
            report->seen[i] |= matches[i];
            report->last[i] = matches[i];
        }
    }
    o->outcome = o->gaps ? "inconclusive" : "complete";
    return OK;
}
#endif

int yen_game_propagate(const char *name, uint64_t pid, const State *target, const State *group,
                       const Pattern *expected, const Pattern *replacement, bool dry,
                       bool authorized, EditReceipt *receipt, Propagation *report) {
    *receipt = (EditReceipt){0};
    const Header *h = &group->h, *t = &target->h;
    Observation *o = &report->window;
    if (dry == authorized || !pid || !expected->size || expected->size > 8 ||
        replacement->size != expected->size ||
        !memcmp(expected->data, replacement->data, expected->size) ||
        (!dry && (o->interval < OBSERVE_MIN_MS || o->interval > 1000 || o->duration < o->interval ||
                  o->duration > OBSERVE_MAX_MS ||
                  (o->duration + o->interval - 1) / o->interval >= OBSERVE_MAX_SAMPLES)))
        return ARGS;
    if (t->count != 1 || target->set.count != 1 || h->count < 2 || h->count > PROPAGATION_MAX ||
        h->count != group->set.count)
        return AMBIGUOUS;
    if (h->version < 2 || h->version > 3 || t->version != 3 || h->type != t->type ||
        h->width != expected->size || h->width != t->width || h->big || h->created != t->created ||
        h->id.pid != pid || t->id.pid != pid || t->id.birth != h->id.birth ||
        t->id.base != h->id.base)
        return STALE;
    const Location *locations = (const Location *)group->set.bits;
    report->target = 0;
    for (size_t i = 0; i < h->count; i++) {
        if (i && locations[i].address < locations[i - 1].address + h->width)
            return ARGS;
        if (!memcmp(locations + i, target->set.bits, sizeof(Location)))
            report->target = i + 1;
        if (memcmp(group->set.values + i * h->width, expected->data, h->width))
            return MISMATCH;
    }
    if (!report->target)
        return STALE;
#ifdef _WIN32
    Identity identity = h->id;
    HANDLE reader = NULL;
    int e = open_game(name, pid, &identity, false, &reader);
    for (size_t i = 0; !e && i < h->count; i++)
        e = check_field(reader, group, locations[i], expected);
    if (!e) {
        InterlockedExchange(&interrupted, 0);
        if (!SetConsoleCtrlHandler(interrupt_watch, TRUE))
            e = UNAVAILABLE;
        else {
            if (InterlockedCompareExchange(&interrupted, 0, 0))
                e = INCOMPLETE;
            else
                e = yen_game_edit(name, pid, target, expected, replacement, dry, false, receipt);
            if (!e && !dry) {
                o->outcome = "inconclusive";
                report->error = sample_group(reader, group, replacement, report, GetTickCount64());
            }
            SetConsoleCtrlHandler(interrupt_watch, FALSE);
        }
    }
    if (reader)
        CloseHandle(reader);
    return e;
#else
    (void)name;
    return UNSUPPORTED;
#endif
}
