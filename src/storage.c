#include "storage.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <windows.h>
#define getcwd _getcwd
#define access _access
#else
#include <dirent.h>
#include <unistd.h>
#endif
static int failure(void) {
    return errno == EACCES || errno == EPERM ? DENIED : errno == ENOENT ? UNAVAILABLE : IO;
}
static FILE *open_file(const char *path, bool write) {
#ifdef _WIN32
    wchar_t name[4096];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, name, 4096)) {
        errno = EINVAL;
        return NULL;
    }
    HANDLE handle = CreateFileW(name, write ? GENERIC_WRITE : GENERIC_READ, FILE_SHARE_READ, NULL,
                                write ? CREATE_NEW : OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (handle == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        errno = error == ERROR_ACCESS_DENIED    ? EACCES
                : error == ERROR_FILE_NOT_FOUND ? ENOENT
                                                : EIO;
        if (!write && error == ERROR_ACCESS_DENIED) {
            DWORD attributes = GetFileAttributesW(name);
            if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY))
                errno = EINVAL;
        }
        return NULL;
    }
    BY_HANDLE_FILE_INFORMATION info;
    if (GetFileType(handle) != FILE_TYPE_DISK || !GetFileInformationByHandle(handle, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
        CloseHandle(handle);
        errno = EINVAL;
        return NULL;
    }
    int fd =
        _open_osfhandle((intptr_t)handle, write ? _O_WRONLY | _O_BINARY : _O_RDONLY | _O_BINARY);
    if (fd < 0) {
        CloseHandle(handle);
        return NULL;
    }
    FILE *f = _fdopen(fd, write ? "wb" : "rb");
    if (!f) {
        int saved = errno;
        _close(fd);
        errno = saved;
    }
    return f;
#else
    int fd = open(path, (write ? O_WRONLY | O_CREAT | O_EXCL : O_RDONLY) | O_NONBLOCK | O_NOFOLLOW,
                  0600);
    if (fd < 0)
        return NULL;
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode)) {
        close(fd);
        errno = EINVAL;
        return NULL;
    }
    FILE *f = fdopen(fd, write ? "wb" : "rb");
    if (!f) {
        int saved = errno;
        close(fd);
        errno = saved;
    }
    return f;
#endif
}
int yen_load(const char *path, Source *s, size_t limit) {
    FILE *f = open_file(path, false);
    if (!f)
        return failure();
    int result = IO;
    if (!fseek(f, 0, SEEK_END)) {
        long n = ftell(f);
        if (n > YEN_MAX || (n >= 0 && (size_t)n > limit))
            result = LIMIT;
        else if (n >= 0 && !fseek(f, 0, SEEK_SET)) {
            s->size = (size_t)n;
            s->data = malloc(s->size + 1);
            if (!s->data)
                result = LIMIT;
            else if (fread(s->data, 1, s->size + 1, f) == s->size && !ferror(f))
                result = OK;
        }
    }
    fclose(f);
    return result;
}
int yen_save(const char *path, Source *s) {
    FILE *f = open_file(path, true);
    if (!f)
        return failure();
    size_t n = fwrite(s->data, 1, s->size, f);
    if (fclose(f) || n != s->size)
        return INCOMPLETE;
    f = open_file(path, false);
    if (!f)
        return VERIFY;
    byte chunk[16384];
    int status = OK;
    for (size_t i = 0; i < n;) {
        size_t len = n - i < sizeof chunk ? n - i : sizeof chunk;
        if (fread(chunk, 1, len, f) != len || memcmp(chunk, s->data + i, len)) {
            status = VERIFY;
            break;
        }
        i += len;
    }
    if (status == OK && (fgetc(f) != EOF || ferror(f)))
        status = VERIFY;
    fclose(f);
    return status;
}
int yen_live(Source *s, const Identity *expected) {
#ifdef _WIN32
    Identity *id = &s->id;
    if (!id->pid || id->pid > UINT32_MAX || !id->length || id->length > MAX_LIVE ||
        id->base > UINTPTR_MAX - id->length)
        return ARGS;
    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, (DWORD)id->pid);
    if (!h)
        return GetLastError() == ERROR_ACCESS_DENIED ? DENIED : UNAVAILABLE;
    FILETIME creation, exit_time, kernel, user;
    MEMORY_BASIC_INFORMATION info;
    int result = UNAVAILABLE;
    SIZE_T n = 0;
    const void *address = (const void *)(uintptr_t)id->base;
    if (!GetProcessTimes(h, &creation, &exit_time, &kernel, &user))
        goto done;
    id->birth = ((uint64_t)creation.dwHighDateTime << 32) | creation.dwLowDateTime;
    if (!id->birth) {
        result = UNSUPPORTED;
        goto done;
    }
    if (expected && expected->birth != id->birth) {
        result = STALE;
        goto done;
    }
    if (!VirtualQueryEx(h, address, &info, sizeof info))
        goto done;
    if (info.State != MEM_COMMIT || info.Type != MEM_PRIVATE ||
        (info.Protect != PAGE_READWRITE && info.Protect != PAGE_READONLY) ||
        id->length > info.RegionSize - (id->base - (uintptr_t)info.BaseAddress)) {
        result = UNSUPPORTED;
        goto done;
    }
    s->size = (size_t)id->length;
    s->data = malloc(s->size);
    if (!s->data) {
        result = LIMIT;
        goto done;
    }
    if (ReadProcessMemory(h, address, s->data, s->size, &n) && n == s->size)
        result = OK;
done:
    CloseHandle(h);
    return result;
#else
    (void)s;
    (void)expected;
    return UNSUPPORTED;
#endif
}
static uint64_t update(uint64_t h, const byte *p, size_t n) {
    for (size_t i = 0; i < n; i++)
        h = (h ^ p[i]) * UINT64_C(1099511628211);
    return h;
}
uint64_t yen_hash(const byte *p, size_t n) { return update(UINT64_C(14695981039346656037), p, n); }
_Static_assert(sizeof(Context) == 8, "Context layout");
static size_t guard_bytes(const Header *h) { return h->version == 4 ? sizeof(Context) : 0; }
static size_t index_bytes(const Header *h) {
    return h->version >= 2 ? h->count * sizeof(Location) : (h->size + 7) / 8;
}
static uint64_t checksum(const State *s, const Checkpoint *cp) {
    uint64_t head = yen_hash((const byte *)&s->h, sizeof s->h);
    if (s->h.version == 4)
        head = update(head, (const byte *)&s->guard, sizeof s->guard);
    if (cp)
        head = update(head, (const byte *)cp, sizeof *cp);
    return update(update(head, s->set.bits, index_bytes(&s->h)), s->set.values,
                  s->h.count * s->h.width);
}
uint64_t yen_state_checksum(const State *s) { return checksum(s, NULL); }
bool yen_name(const char *name) {
    return *name && strlen(name) <= 48 &&
           !name[strspn(name, "abcdefghijklmnopqrstuvwxyz0123456789_-")];
}
static int store(const char *path, State *s, bool replace, const Checkpoint *cp) {
    char temp[1100];
    int len = snprintf(temp, sizeof temp, "%s.tmp", path);
    if (len < 0 || (size_t)len >= sizeof temp)
        return ARGS;
    FILE *f = open_file(temp, true);
    if (!f)
        return failure();
    uint64_t check = checksum(s, cp);
    size_t bytes = s->h.count * s->h.width, bits = index_bytes(&s->h);
    bool good = (!cp || fwrite(cp, sizeof *cp, 1, f) == 1) &&
                fwrite(&s->h, sizeof s->h, 1, f) == 1 &&
                (s->h.version != 4 || fwrite(&s->guard, sizeof s->guard, 1, f) == 1) &&
                (!bits || fwrite(s->set.bits, 1, bits, f) == bits) &&
                (!bytes || fwrite(s->set.values, 1, bytes, f) == bytes) &&
                fwrite(&check, sizeof check, 1, f) == 1;
    if (fclose(f) || !good) {
        remove(temp);
        return INCOMPLETE;
    }
#ifdef _WIN32
    good = MoveFileExA(temp, path, replace ? MOVEFILE_REPLACE_EXISTING : 0) != 0;
#else
    good = replace ? rename(temp, path) == 0 : link(temp, path) == 0;
#endif
    if (!good || !replace)
        remove(temp);
    return good ? OK : SESSION;
}
int yen_store(const char *path, State *s, bool replace) { return store(path, s, replace, NULL); }

#define CHECKPOINT_V1 UINT64_C(0x315450434e4559)
static bool fits_checkpoint(const Header *h) {
    return h->count <= CHECKPOINT_COUNT && sizeof(Checkpoint) + sizeof *h + guard_bytes(h) +
                                                   index_bytes(h) + h->count * h->width + 8 <=
                                               CHECKPOINT_BYTES;
}

int yen_checkpoint(const char *path, State *s, Checkpoint *cp) {
    if (!fits_checkpoint(&s->h))
        return LIMIT;
    cp->format = CHECKPOINT_V1;
    return store(path, s, false, cp);
}

int yen_load_checkpoint(const char *path, State *s, Checkpoint *cp) {
    FILE *f = open_file(path, false);
    if (!f)
        return failure();
    return yen_decode_session(f, s, cp);
}

int yen_fetch(const char *path, State *s) {
    FILE *f = open_file(path, false);
    if (!f)
        return SESSION;
    return yen_decode_session(f, s, NULL);
}
int yen_decode_session(FILE *f, State *s, Checkpoint *cp) {
    Header *h = &s->h;
    int status = CORRUPT;
    if (cp && (fread(cp, sizeof *cp, 1, f) != 1 || cp->format != CHECKPOINT_V1 || !cp->slot ||
               cp->slot > CHECKPOINT_SLOTS || cp->session[48] || cp->event[48] ||
               !yen_name(cp->session) || (*cp->event && !yen_name(cp->event))))
        goto done;
    if (fread(h, sizeof *h, 1, f) != 1 || (h->version < 1 || h->version > 4) || h->size > YEN_MAX ||
        h->type >= 12 || !h->width || h->width > YEN_PATTERN ||
        (yen_types[h->type].size && yen_types[h->type].size != h->width) || h->start > h->end ||
        h->end > h->size || !h->step || h->step > YEN_MAX || h->big > 1 || h->op >= OP_COUNT ||
        h->count > MAX_STATE / h->width)
        goto done;
    if (h->version >= 2 &&
        ((yen_types[h->type].kind == RAW || yen_types[h->type].kind == YEN_BOOLEAN) ||
         (h->step != 1 && h->step != h->width) || h->count > GAME_MAX ||
         yen_expired_total(h) > GAME_MAX - h->count || !h->id.pid || !h->id.birth || h->id.length ||
         h->big || h->start || h->size != h->count || h->end != h->count))
        goto done;
    if (h->version == 1 && h->count > (h->end - h->start + h->step - 1) / h->step)
        goto done;
    if (h->version == 4 &&
        (!yen_context_type(h) || h->count != 1 || fread(&s->guard, sizeof s->guard, 1, f) != 1 ||
         !yen_valid_delta(s->guard.relative)))
        goto done;
    if (cp && !fits_checkpoint(h))
        goto done;
    size_t prefix = (cp ? sizeof *cp : 0) + guard_bytes(h);
    size_t bits = index_bytes(h), bytes = h->count * h->width;
    if (fseek(f, 0, SEEK_END) || ftell(f) != (long)(prefix + sizeof *h + bits + bytes + 8) ||
        fseek(f, (long)(prefix + sizeof *h), SEEK_SET))
        goto done;
    s->set.bits = malloc(bits + 1);
    s->set.values = malloc(bytes + 1);
    if (!s->set.bits || !s->set.values) {
        status = LIMIT;
        goto done;
    }
    uint64_t check;
    if (fread(s->set.bits, 1, bits, f) != bits || fread(s->set.values, 1, bytes, f) != bytes ||
        fread(&check, 8, 1, f) != 1 || check != checksum(s, cp))
        goto done;
    if (h->version >= 2) {
        const Location *loc = (const Location *)s->set.bits;
        for (size_t i = 0; i < h->count; i++) {
            if (!loc[i].allocation || loc[i].address < loc[i].allocation ||
                loc[i].address > UINTPTR_MAX - h->width || loc[i].address % h->step ||
                (i && loc[i - 1].address >= loc[i].address))
                goto done;
        }
        uint64_t address;
        if (h->version == 4 && !yen_relative(loc[0], s->guard.relative, &address))
            goto done;
        s->set.count = h->count;
        status = OK;
        goto done;
    }
    for (size_t i = 0; i < bits; i++)
        if (s->set.bits[i]) {
            for (size_t j = i * 8; j < i * 8 + 8; j++)
                if (yen_selected(&s->set, j)) {
                    if (j < h->start || j + h->width > h->end || (j - h->start) % h->step)
                        goto done;
                    s->set.count++;
                }
        }
    if (s->set.count == h->count)
        status = OK;
done:
    fclose(f);
    return status;
}
int yen_delete(const char *path, bool checkpoint) {
    if (!checkpoint) {
        for (unsigned slot = 1; slot <= CHECKPOINT_SLOTS; slot++) {
            char sibling[1100];
            snprintf(sibling, sizeof sibling, "%.*s.%u.yen", (int)strlen(path) - 4, path, slot);
            FILE *f = open_file(sibling, false);
            if (f) {
                fclose(f);
                return SESSION;
            }
            if (errno != ENOENT)
                return IO;
        }
    }
    return remove(path) ? SESSION : OK;
}
static void entry(const char *file, SessionVisitor visit, void *ctx) {
    size_t n = strlen(file);
    if (n <= 8 || n > 56 || strncmp(file, "yen-", 4) || strcmp(file + n - 4, ".yen"))
        return;
    char name[49] = {0};
    memcpy(name, file + 4, n - 8);
    if (!yen_name(name))
        return;
    if (visit)
        visit(ctx, name);
}
int yen_visit_sessions(const char *dir, SessionVisitor visit, void *ctx) {
#ifdef _WIN32
    char pattern[1100];
    snprintf(pattern, sizeof pattern, "%s/*", dir);
    WIN32_FIND_DATAA item;
    HANDLE h = FindFirstFileA(pattern, &item);
    if (h == INVALID_HANDLE_VALUE)
        return UNAVAILABLE;
#else
    DIR *d = opendir(dir);
    if (!d)
        return failure();
#endif
#ifdef _WIN32
    do {
        entry(item.cFileName, visit, ctx);
    } while (FindNextFileA(h, &item));
    FindClose(h);
#else
    struct dirent *item;
    while ((item = readdir(d)))
        entry(item->d_name, visit, ctx);
    closedir(d);
#endif
    return OK;
}
static void list_session(void *ctx, const char *name) {
    bool *first = ctx;
    printf("%s\"%s\"", *first ? "\"sessions\":[" : ",", name);
    *first = false;
}

int yen_list(const char *dir, bool quiet) {
    bool first = true;
    int e = yen_visit_sessions(dir, quiet ? NULL : list_session, &first);
    if (!e && !quiet)
        printf("%s]", first ? "\"sessions\":[" : "");
    return e;
}

void yen_doctor(const char *dir, bool omit_path) {
    char cwd[4096];
    const char *tmp = getenv("TEMP");
    if (!tmp)
        tmp = getenv("TMPDIR");
#ifndef _WIN32
    if (!tmp)
        tmp = "/tmp";
#endif
    printf(",\"session_access\":%s,\"temp_access\":%s,\"cwd\":", access(dir, 6) ? "false" : "true",
           tmp && !access(tmp, 6) ? "true" : "false");
    if (omit_path) {
        printf("null");
        return;
    }
#ifdef _WIN32
    wchar_t wide[4096];
    if (!_wgetcwd(wide, 4096) || !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, cwd,
                                                      sizeof cwd, NULL, NULL)) {
#else
    if (!getcwd(cwd, sizeof cwd)) {
#endif
        printf("null");
        return;
    }
    putchar('"');
    for (const unsigned char *p = (unsigned char *)cwd; *p; p++) {
        if (*p >= 128) {
            size_t n = *p < 194 ? 0 : *p < 224 ? 2 : *p < 240 ? 3 : *p < 245 ? 4 : 0;
            bool valid = n > 0;
            for (size_t j = 1; j < n && valid; j++)
                valid = (p[j] & 192) == 128;
            if (!valid || (*p == 224 && p[1] < 160) || (*p == 237 && p[1] >= 160) ||
                (*p == 240 && p[1] < 144) || (*p == 244 && p[1] >= 144)) {
                printf("\\ufffd");
                continue;
            }
            fwrite(p, 1, n, stdout);
            p += n - 1;
            continue;
        }
        if (*p < 32 || *p == 127)
            printf("\\u%04x", (unsigned)*p);
        else {
            if (*p == '"' || *p == '\\')
                putchar('\\');
            putchar(*p);
        }
    }
    putchar('"');
}
