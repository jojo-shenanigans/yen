#include "storage.h"
#include "version.h"
#include <errno.h>
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#define PLATFORM "windows"
#define LIVE "true"
#elif defined(__APPLE__)
#define PLATFORM "macos"
#define LIVE "false"
#else
#define PLATFORM "linux"
#define LIVE "false"
#endif
#if defined(__aarch64__) || defined(_M_ARM64)
#define ARCH "arm64"
#else
#define ARCH "x86_64"
#endif
/* Some MinGW GCC versions check formats against MSVCRT even with ANSI stdio. */
#if defined(__MINGW64__) && defined(_WIN64)
_Static_assert(_Generic((size_t)0, uint64_t: 1, default: 0), "Expected 64-bit MinGW size_t");
#define YEN_PRI_SIZE PRIu64
#else
#define YEN_PRI_SIZE "zu"
#endif

enum { PAGE_MAX = 1000, MAX_OPTIONS = 40 };
typedef struct {
    const char *name, *options;
} Command;
#define INPUT " input source pid base length "
#define TYPE " type endian width "
#define RANGE " start end align limit skip timeout "
#define SESSION_COMMANDS " show delete list checkpoint fork history health diff "
#define SESSION_OPTS " session dir "
#define FILTER " op value high tolerance unknown changed unchanged increased decreased "
static const Command commands[] = {
    {"help", " "},
    {"version", " "},
    {"doctor", " dir no-path "},
    {"capabilities", " "},
    {"inspect", INPUT},
    {"read", INPUT TYPE " offset "},
    {"write", SESSION_OPTS " game pid source input output expect value offset dry-run verify-for "
                           "interval peers peer-slot authorize-propagation " TYPE},
    {"restore", SESSION_OPTS
     " game pid source input original output offset expect dry-run verify-for interval " TYPE},
    {"snapshot", INPUT " output "},
    {"baseline", SESSION_OPTS " game " INPUT " candidates timeout "},
    {"record", SESSION_OPTS " game " INPUT " event amount timeout "},
    {"discover", SESSION_OPTS " balance candidates pairs timeout "},
    {"relate", SESSION_OPTS " balance earned spent candidates timeout "},
    {"suggest", SESSION_OPTS " timeout "},
    {"groups", SESSION_OPTS " timeout "},
    {"forget", SESSION_OPTS},
    {"context", SESSION_OPTS " game pid as relative value "},
    {"scan", " game " INPUT TYPE RANGE FILTER SESSION_OPTS},
    {"aob", INPUT RANGE " pattern max-pattern "},
    {"compare", INPUT TYPE RANGE FILTER " previous "},
    {"refine", " game " INPUT FILTER SESSION_OPTS " limit skip timeout "},
    {"wait",
     SESSION_OPTS " game pid timeout interval changed increased decreased value stable-for "},
    {"watch", SESSION_OPTS " game pid duration interval "},
    {"matches", SESSION_OPTS " limit skip slot "},
    {"show", SESSION_OPTS},
    {"fork", SESSION_OPTS " slot as candidate game " INPUT FILTER " limit skip timeout "},
    {"history", SESSION_OPTS " limit skip "},
    {"health", SESSION_OPTS " game " INPUT " timeout "},
    {"diff", SESSION_OPTS " slot to limit skip "},
    {"checkpoint", SESSION_OPTS " slot event "},
    {"delete", SESSION_OPTS " slot "},
    {"list", " dir "}};
static const char *const errors[] = {"OK",
                                     "IO_ERROR",
                                     "INVALID_ARGUMENT",
                                     "SOURCE_UNAVAILABLE",
                                     "PERMISSION_DENIED",
                                     "INVALID_OFFSET",
                                     "VALUE_MISMATCH",
                                     "INVALID_SESSION",
                                     "TIMEOUT",
                                     "UNSUPPORTED",
                                     "INTERNAL",
                                     "CORRUPT_DATA",
                                     "RESOURCE_LIMIT",
                                     "STALE_SOURCE",
                                     "INCOMPLETE",
                                     "VERIFICATION_FAILED",
                                     "AMBIGUOUS_TARGET"};
static const char *const advice[] = {
    "",
    "Check paths and use a new destination.",
    "Check command help, arguments and ranges.",
    "Check the file or running instance.",
    "Check access without elevating privileges.",
    "Choose a range inside the source.",
    "Re-read the value and confirm the expected bytes.",
    "Check the session name or start a new scan.",
    "Retry with a smaller range or longer timeout.",
    "Check source capabilities and readable region.",
    "Report this failure.",
    "Check data representation or rebuild the session.",
    "Reduce the input, pattern or candidate range.",
    "Start a new scan for this source.",
    "Check for partial effects. Do not retry automatically.",
    "Verification failed. Inspect the target without repeating the edit.",
    "Select a single game instance by PID and refine to one candidate."};
typedef struct {
    const Command *cmd;
    const char *key[MAX_OPTIONS], *val[MAX_OPTIONS];
    int count;
    bool json, quiet, help;
} Args;
static bool equal(const char *a, const char *b) { return a && b && !strcmp(a, b); }
static const char *get(const Args *a, const char *key) {
    for (int i = 0; i < a->count; i++)
        if (equal(a->key[i], key))
            return a->val[i];
    return NULL;
}
static bool includes(const char *list, const char *s) {
    char word[64];
    if (!*s || strlen(s) > 50 || strchr(s, ' '))
        return false;
    snprintf(word, sizeof word, " %s ", s);
    return strstr(list, word) != NULL;
}
static int parse(Args *a, int argc, char **argv) {
    int i = 1;
    bool session = false;
    for (int j = 1; j < argc; j++)
        if (equal(argv[j], "--json"))
            a->json = true;
    while (i < argc && equal(argv[i], "--json"))
        i++;
    if (i < argc && equal(argv[i], "session")) {
        session = true;
        i++;
    }
    const char *name = i < argc ? argv[i++] : "help";
    if (equal(name, "first-scan"))
        name = "scan";
    if (equal(name, "next-scan"))
        name = "refine";
    if (equal(name, "--help"))
        name = "help";
    if (equal(name, "--version"))
        name = "version";
    if (session != includes(SESSION_COMMANDS, name))
        return ARGS;
    for (size_t j = 0; j < sizeof commands / sizeof *commands; j++)
        if (equal(name, commands[j].name))
            a->cmd = commands + j;
    if (!a->cmd)
        return ARGS;
    for (; i < argc; i++) {
        const char *k = argv[i];
        if (strncmp(k, "--", 2))
            return ARGS;
        k += 2;
        if (equal(k, "json") || equal(k, "no-color"))
            continue;
        if (equal(k, "help")) {
            a->help = true;
            continue;
        }
        if (equal(k, "quiet")) {
            a->quiet = true;
            continue;
        }
        if (!includes(a->cmd->options, k) || get(a, k) || a->count >= MAX_OPTIONS)
            return ARGS;
        const char *v = "1";
        if (!includes(" no-path dry-run authorize-propagation unknown changed unchanged increased "
                      "decreased ",
                      k)) {
            if (++i >= argc || !*argv[i] || !strncmp(argv[i], "--", 2))
                return ARGS;
            v = argv[i];
        }
        if (equal(k, "type")) {
            if (equal(v, "4bytes"))
                v = "i32";
            else if (equal(v, "float"))
                v = "f32";
            else if (equal(v, "double"))
                v = "f64";
        }
        a->key[a->count] = k;
        a->val[a->count++] = v;
    }
    return a->quiet && a->json ? ARGS : OK;
}
static bool number(const Args *a, const char *key, uint64_t fallback, uint64_t max, size_t *out) {
    const char *s = get(a, key);

    uint64_t n = fallback;
    if (s && !yen_number(s, &n))
        return false;
    *out = n;
    return n <= max;
}
static void capabilities(const Args *a, const char *dir) {
    printf(
        "\"version\":\"" YEN_VERSION "\",\"platform\":\"" PLATFORM "\",\"arch\":\"" ARCH
        "\",\"formats\":[\"json\",\"text\"],\"sources\":[{\"kind\":\"dump\",\"available\":true,"
        "\"writable\":false,\"copy_edit\":true},{\"kind\":\"runtime\",\"available\":" LIVE
        ",\"writable\":" LIVE ",\"game_scan\":" LIVE ",\"conditional_game_edit\":" LIVE
        ",\"restriction\":\"Only unique numeric game sessions can be edited. Known ranges are read-"
        "only\"}],\"limits\":{\"game_candidates\":%d,\"input\":%d,\"runtime\":%d,\"session_"
        "values\":%d,\"limit\":%d,"
        "\"pattern\":%d},\"aob\":[\"DE\",\"??\",\"D?\",\"?E\"],\"session_versions\":[1,2,3,4],"
        "\"commands\":[",
        GAME_MAX, YEN_MAX, MAX_LIVE, MAX_STATE, PAGE_MAX, YEN_PATTERN);
    for (size_t i = 0; i < sizeof commands / sizeof *commands; i++)
        printf("%s\"%s%s\"", i ? "," : "",
               includes(SESSION_COMMANDS, commands[i].name) ? "session " : "", commands[i].name);
    printf("],\"persistent\":true,\"types\":[");
    for (int i = 0; i < 12; i++)
        printf("%s\"%s\"", i ? "," : "", yen_types[i].name);
    printf("],\"operators\":[");
    for (int i = 0; i < OP_COUNT; i++)
        printf("%s\"%s\"", i ? "," : "", yen_ops[i]);
    printf("]");
    if (equal(a->cmd->name, "doctor"))
        yen_doctor(dir, get(a, "no-path") != NULL);
}
typedef struct {
    size_t offset;
    char text[YEN_TEXT];
} Row;
typedef struct {
    Source src, previous;
    State old, next;
    Query q;
    Row *rows;
    size_t skip, limit, seen, used;
    size_t timeout;
    double start;
    bool human;
    const Identity *restart;
} Work;
static double now(void) {
#ifdef _WIN32
    LARGE_INTEGER ticks, frequency;
    QueryPerformanceCounter(&ticks);
    QueryPerformanceFrequency(&frequency);
    return (double)ticks.QuadPart * 1000 / (double)frequency.QuadPart;
#else
    struct timespec t = {0};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1000 + (double)t.tv_nsec / 1e6;
#endif
}
static bool collect(void *ctx, size_t i, const byte *p) {
    Work *w = ctx;
    if (w->seen++ >= w->skip && w->used < w->limit) {
        Row *r = w->rows + w->used++;
        r->offset = i;
        if (!yen_format(&w->q, p, r->text))
            return false;
    }
    return true;
}
static void page(const Work *w, size_t total) {
    if (w->human) {
        printf("%" YEN_PRI_SIZE " match%s (%s), showing %" YEN_PRI_SIZE, total,
               total == 1 ? "" : "es", w->q.type->name, w->used);
        for (size_t i = 0; i < w->used; i++)
            printf("\n  0x%-16" PRIx64 "  %s", (uint64_t)w->rows[i].offset, w->rows[i].text);
        return;
    }
    printf("\"type\":\"%s\",\"total_matches\":%" PRIu64 ",\"returned_matches\":%" PRIu64
           ",\"complete\":true,"
           "\"truncated\":%s,\"matches\":[",
           w->q.type->name, (uint64_t)total, (uint64_t)w->used, total > w->used ? "true" : "false");
    for (size_t i = 0; i < w->used; i++)
        printf("%s{\"offset\":\"0x%" PRIx64 "\",\"value\":\"%s\"}", i ? "," : "",
               (uint64_t)w->rows[i].offset, w->rows[i].text);
    printf("]");
}
static int read_slot(char path[1050], const char *dir, const char *name, size_t slot, State *state,
                     Checkpoint *cp) {
    snprintf(path, 1050, "%s/yen-%s.%" YEN_PRI_SIZE ".yen", dir, name, slot);
    int e = yen_load_checkpoint(path, state, cp);
    if (!e && (cp->slot != slot || !equal(cp->session, name)))
        return CORRUPT;
    return e;
}
static void saved(const Header *h, const char *value) {
    uint64_t now_sec = (uint64_t)time(NULL);
    printf("\"evidence\":\"saved\",\"type\":\"%s\",\"total_matches\":%" PRIu64
           ",\"updated\":%" PRIu64 ",\"age_seconds\":%" PRIu64,
           yen_types[h->type].name, h->count, h->updated,
           now_sec > h->updated ? now_sec - h->updated : 0);
    if (h->count == 1)
        printf(",\"saved_value\":\"%s\"", value);
}
static int health(const Args *a, Work *w, bool checked) {
    char value[YEN_TEXT] = {0}, current[YEN_TEXT] = {0};
    if ((w->old.set.count == 1 && !yen_format(&w->q, w->old.set.values, value)) ||
        (checked && w->next.set.count == 1 && !yen_format(&w->q, w->next.set.values, current)))
        return CORRUPT;
    if (!a->quiet) {
        saved(&w->old.h, value);
        if (!checked)
            printf(",\"eligible_candidates\":null");
        else {
            printf(",\"checked_source\":\"%s\",\"eligible_candidates\":%" YEN_PRI_SIZE,
                   w->old.h.id.pid ? "live" : "file", w->next.set.count);
            if (w->next.set.count == 1)
                printf(",\"current_value\":\"%s\"", current);
        }
    }
    return OK;
}
static int history(const Args *a, Work *w, const char *dir, const char *name) {
    struct {
        Checkpoint cp;
        Header h;
        char value[YEN_TEXT];
    } entries[CHECKPOINT_SLOTS] = {0};
    size_t n = 0;
    for (size_t i = 1; i <= CHECKPOINT_SLOTS; i++) {
        State s = {0};
        char path[1050];
        int e = read_slot(path, dir, name, i, &s, &entries[n].cp);
        if (e == UNAVAILABLE)
            continue;
        if (!e) {
            entries[n].h = s.h;
            Query q = {.type = yen_types + s.h.type, .big = s.h.big != 0, .width = s.h.width};
            if (s.set.count == 1 && !yen_format(&q, s.set.values, entries[n].value))
                e = CORRUPT;
        }
        free(s.set.bits);
        free(s.set.values);
        if (e)
            return e;
        n++;
    }
    int e = health(a, w, false);
    if (e || a->quiet)
        return e;
    size_t count = w->skip < n ? n - w->skip : 0;
    if (count > w->limit)
        count = w->limit;
    printf(",\"total_checkpoints\":%" YEN_PRI_SIZE ",\"returned_checkpoints\":%" YEN_PRI_SIZE
           ",\"history\":[",
           n, count);
    for (size_t i = 0; i < count; i++) {
        size_t j = w->skip + i;
        Checkpoint *cp = &entries[j].cp;
        printf("%s{\"slot\":%" PRIu64 ",", i ? "," : "", cp->slot);
        if (*cp->event)
            printf("\"reported_event\":\"%s\",", cp->event);
        saved(&entries[j].h, entries[j].value);
        printf("}");
    }
    printf("]");
    return OK;
}
static int diff(const Args *a, Work *w, const char *dir, const char *name, size_t slot) {
    size_t to;
    if (!number(a, "to", 0, CHECKPOINT_SLOTS, &to) || to == slot || (get(a, "to") && !to))
        return ARGS;
    char path[1050];
    Checkpoint cp;
    snprintf(path, sizeof path, "%s/yen-%s.yen", dir, name);
    int e = to ? read_slot(path, dir, name, to, &w->next, &cp) : yen_fetch(path, &w->next);
    if (e)
        return e;
    const Header *x = &w->old.h, *y = &w->next.h;
    bool game = x->version >= 2;
    uint64_t lost = yen_expired_total(y) - yen_expired_total(x);
    if (x->created != y->created || x->updated > y->updated || game != (y->version >= 2) ||
        x->version > y->version || x->type != y->type || x->width != y->width ||
        x->step != y->step || x->big != y->big ||
        (!game && (x->size != y->size || x->start != y->start || x->end != y->end)) ||
        x->id.pid != y->id.pid || x->id.birth != y->id.birth || x->id.base != y->id.base ||
        x->id.length != y->id.length || x->count < y->count || lost > x->count - y->count)
        return STALE;
    w->q.op = CHANGED;
    if (!yen_diff(&w->q, game, &w->old.set, &w->next.set, collect, w))
        return STALE;
    if (!a->quiet) {
        printf("\"evidence\":\"saved\",\"changed\":%" YEN_PRI_SIZE ",\"unchanged\":%" PRIu64
               ",\"filtered\":%" PRIu64 ",\"expired\":%" PRIu64 ",",
               w->seen, y->count - w->seen, x->count - y->count - lost, lost);
        if (game)
            printf("\"addressing\":\"absolute\",");
        page(w, w->seen);
    }
    return OK;
}
static int acquire(const Args *a, Source *s, const Identity *expected, size_t limit) {
    const char *source = get(a, "source");
    if (equal(source, "runtime")) {
        if (get(a, "input") || !yen_number(get(a, "pid"), &s->id.pid) ||
            !yen_number(get(a, "base"), &s->id.base) ||
            !yen_number(get(a, "length"), &s->id.length))
            return ARGS;
        if (expected && (expected->pid != s->id.pid || expected->base != s->id.base ||
                         expected->length != s->id.length))
            return STALE;
        return yen_live(s, expected);
    }
    if ((source && !equal(source, "dump")) || get(a, "pid") || get(a, "base") || get(a, "length") ||
        !get(a, "input"))
        return ARGS;
    if (expected && expected->pid)
        return STALE;
    return yen_load(get(a, "input"), s, limit);
}
static int type_options(const Args *a, Query *q) {
    for (int i = 0; i < 12; i++)
        if (equal(get(a, "type"), yen_types[i].name))
            q->type = yen_types + i;
    if (!q->type)
        return ARGS;
    q->big = equal(get(a, "endian"), "big");
    if (get(a, "endian") && !q->big && !equal(get(a, "endian"), "little"))
        return ARGS;
    q->width = q->type->size;
    if (q->width)
        return get(a, "width") ? ARGS : OK;
    if (get(a, "endian") || !number(a, "width", 0, YEN_PATTERN, &q->width))
        return ARGS;
    return OK;
}
static int edit(const Args *a, Work *w) {
    Query *q = &w->q;
    Source *s = &w->src;
    uint64_t offset;
    bool read = equal(a->cmd->name, "read"), restore = equal(a->cmd->name, "restore");
    Pattern expected, replacement;
    if (!yen_number(get(a, "offset"), &offset))
        return ARGS;
    if (!read) {
        if (!get(a, "output") || !yen_parse(q->type, q->big, get(a, "expect"), &expected))
            return ARGS;
        if (!q->width)
            q->width = expected.size;
        if (q->width != expected.size)
            return ARGS;
    }
    if (!q->width)
        return ARGS;
    if (offset > s->size || q->width > s->size - offset)
        return OFFSET;
    byte *p = s->data + offset;
    char before[YEN_TEXT], after[YEN_TEXT];
    if (!yen_format(q, p, before))
        return CORRUPT;
    if (!read) {
        if (memcmp(p, expected.data, q->width))
            return MISMATCH;
        if (restore) {
            if (!get(a, "original"))
                return ARGS;
            int e = yen_load(get(a, "original"), &w->previous, YEN_MAX);
            if (e)
                return e;
            const byte *orig = w->previous.data;
            if (w->previous.size != s->size || memcmp(orig, s->data, offset) ||
                memcmp(orig + offset + q->width, p + q->width, s->size - offset - q->width))
                return STALE;
            memcpy(p, orig + offset, q->width);
        } else {
            if (!yen_parse(q->type, q->big, get(a, "value"), &replacement) ||
                replacement.size != q->width)
                return ARGS;
            memcpy(p, replacement.data, q->width);
        }
        if (!yen_format(q, p, after))
            return CORRUPT;
        if (!get(a, "dry-run")) {
            int e = yen_save(get(a, "output"), s);
            if (e)
                return e;
        }
    }
    if (!a->quiet && !a->json) {
        printf("0x%" PRIx64 " (%s): %s", offset, q->type->name, before);
        if (!read)
            printf(" -> %s (%s)", after, get(a, "dry-run") ? "preview" : "copy verified");
    } else if (!a->quiet) {
        printf("\"offset\":\"0x%" PRIx64 "\",\"type\":\"%s\",\"value\":\"%s\"", offset,
               q->type->name, read ? before : after);
        if (!read)
            printf(",\"original\":\"%s\",\"verified\":%s", before,
                   get(a, "dry-run") ? "false" : "true");
    }
    return OK;
}
static int filter(const Args *a, Query *q, bool prior) {
    const char *op = get(a, "op"), *value = get(a, "value"), *high = get(a, "high");
    for (int i = 0; i < OP_COUNT; i++)
        if (i != EQ && get(a, yen_ops[i])) {
            if (op)
                return ARGS;
            op = yen_ops[i];
        }
    if (!op)
        op = value                                             ? "eq"
             : (get(a, "as") || equal(a->cmd->name, "health")) ? "unknown"
             : prior                                           ? "changed"
                                                               : "";
    int index = 0;
    while (index < OP_COUNT && !equal(op, yen_ops[index]))
        index++;
    if (index == OP_COUNT || (!prior && index >= CHANGED))
        return ARGS;
    q->op = (enum op)index;
    if ((value != NULL) != ((index >= EQ && index <= BETWEEN) || index >= PLUS) ||
        (high != NULL) != (index == BETWEEN))
        return ARGS;
    if (value) {
        if (!yen_parse(q->type, q->big, value, &q->low))
            return ARGS;
        if (!q->width)
            q->width = q->low.size;
        if (q->width != q->low.size)
            return ARGS;
    }
    if (!q->width)
        return ARGS;
    if (high && (!yen_parse(q->type, q->big, high, &q->high) || q->width != q->high.size ||
                 !yen_compare(q, q->low.data, NULL)))
        return ARGS;
    if (index >= PLUS && (*value == '-' || q->type->kind == RAW || q->type->kind == YEN_BOOLEAN))
        return ARGS;
    const char *tol = get(a, "tolerance");
    if (tol) {
        char *end;
        errno = 0;
        q->tolerance = strtod(tol, &end);
        if (q->type->kind != YEN_FLOAT || errno || *end || !(q->tolerance <= DBL_MAX) ||
            q->tolerance < 0)
            return ARGS;
    }
    return OK;
}
static bool expired(void *ctx) {
    Work *w = ctx;
    return w->timeout && now() - w->start >= (double)w->timeout;
}
// Behavioral evidence lives outside the editable session namespace.
static void behavior_path(char path[1050], const char *dir, const char *name, size_t slot) {
    snprintf(path, 1050, "%s/yen-%s.b%" YEN_PRI_SIZE ".yen", dir, name, slot);
}
static int load_frame(const char *path, const char *name, size_t slot, State *state,
                      Checkpoint *cp) {
    int e = yen_load_checkpoint(path, state, cp);
    if (e)
        return e;
    const Header *h = &state->h;
    if (h->version == 4 || cp->slot != slot || !equal(cp->session, name) || h->type != 4 ||
        h->big || h->step != 4 || h->start || h->op != ANY ||
        (h->version == 1 && (h->size > MAX_LIVE || h->end != 4 * h->count)) ||
        (slot == 1 && !equal(cp->event, "baseline") && !equal(cp->event, "partial")))
        return CORRUPT;
    return OK;
}
static int capture(const Args *a, Work *w, const State *prior, size_t limit) {
    Query q = {.type = yen_types + 4, .width = 4, .step = 4, .op = ANY, .cancel = expired};
    State *next = &w->next;
    const char *game = get(a, "game");
    if (game) {
        uint64_t pid = 0;
        if (get(a, "input") || get(a, "base") || get(a, "length") || get(a, "source") ||
            (get(a, "pid") && (!yen_number(get(a, "pid"), &pid) || !pid)))
            return ARGS;
        if (prior && prior->h.version == 1)
            return STALE;
        next->candidate_limit = limit;
        return yen_game(game, pid, &q, prior, next, w);
    }
    if (prior && prior->h.version != 1)
        return STALE;
    Source *s = &w->src;
    int e = acquire(a, s, prior ? &prior->h.id : NULL, MAX_LIVE);
    if (e)
        return e;
    if (prior && prior->h.size != s->size)
        return STALE;
    q.end = prior ? prior->h.end : (s->size / 4 < limit ? s->size / 4 : limit) * 4;
    next->set.bits = calloc(1, (s->size + 7) / 8 + 1);
    next->set.values = malloc(q.end + 1);
    if (!next->set.bits || !next->set.values)
        return LIMIT;
    if (!yen_scan(&q, (Buffer){s->data, s->size}, NULL, &next->set, NULL, w))
        return TIMEOUT;
    uint64_t stamp = (uint64_t)time(NULL);
    next->h = (Header){1,
                       prior ? prior->h.created : stamp,
                       stamp,
                       0,
                       s->size,
                       4,
                       4,
                       0,
                       q.end,
                       4,
                       0,
                       ANY,
                       next->set.count,
                       s->id};
    return OK;
}
static void coverage(const State *s, const Checkpoint *cp) {
    bool partial = equal(cp->event, "partial");
    printf("\"coverage\":\"%s\",\"retained\":%" YEN_PRI_SIZE ",\"excluded\":",
           partial ? "partial" : "complete", s->set.count);
    if (partial && s->h.version >= 2)
        printf("null");
    else
        printf("%" PRIu64, s->h.version == 1 ? s->h.size / 4 - s->h.count : 0);
}
static int baseline(const Args *a, Work *w, const char *dir, const char *name) {
    char path[1050];
    behavior_path(path, dir, name, 1);
    Checkpoint cp = {.slot = 1};
    if (!get(a, "game") && !get(a, "input") && !get(a, "source")) {
        if (get(a, "pid") || get(a, "base") || get(a, "length") || get(a, "candidates") ||
            get(a, "timeout"))
            return ARGS;
        int e = load_frame(path, name, 1, &w->old, &cp);
        if (e == UNAVAILABLE) {
            if (!a->quiet)
                printf("\"coverage\":\"missing\",\"retained\":0,\"excluded\":null");
            return OK;
        }
        if (!e && !a->quiet)
            coverage(&w->old, &cp);
        return e;
    }
    size_t limit;
    if (!number(a, "candidates", CHECKPOINT_COUNT, CHECKPOINT_COUNT, &limit) || !limit ||
        !number(a, "timeout", 5000, 60000, &w->timeout) || !w->timeout)
        return ARGS;
    int e = capture(a, w, NULL, limit);
    if (e)
        return e;
    State *s = &w->next;
    if (!s->set.count)
        return INCOMPLETE;
    bool partial = s->h.version == 1 ? s->h.size / 4 > s->set.count : s->set.count == limit;
    strcpy(cp.session, name);
    strcpy(cp.event, partial ? "partial" : "baseline");
    if (expired(w))
        return TIMEOUT;
    e = yen_checkpoint(path, s, &cp);
    if (!e && !a->quiet)
        coverage(s, &cp);
    return e;
}
static const char *const actions[] = {"baseline", "earn", "spend", "idle", "unknown"};
static bool parse_event(const char *label, Event *event) {
    for (int i = EARN; i <= UNKNOWN; i++) {
        size_t len = strlen(actions[i]);
        if (strncmp(label, actions[i], len))
            continue;
        event->action = (enum action)i;
        if (!label[len])
            return true;
        uint64_t amount;
        if (label[len] != '_' || i == IDLE || !yen_number(label + len + 1, &amount) || !amount ||
            amount > UINT32_MAX)
            return false;
        event->amount = (uint32_t)amount;
        return true;
    }
    return false;
}
typedef struct {
    State frames[FRAME_LIMIT];
    Checkpoint base;
    Behavior behavior;
    size_t count;
} Trace;

static int read_trace(Trace *trace, const char *dir, const char *name, Work *w) {
    for (size_t i = 0; i < FRAME_LIMIT; i++) {
        char path[1050];
        behavior_path(path, dir, name, i + 1);
        State *s = &trace->frames[i];
        Checkpoint cp;
        int e = load_frame(path, name, i + 1, s, &cp);
        if (e == UNAVAILABLE)
            continue;
        if (e)
            return e;
        if (trace->count != i)
            return INCOMPLETE;
        if (expired(w))
            return TIMEOUT;
        trace->count++;
        if (!i) {
            trace->base = cp;
            continue;
        }
        if (!parse_event(cp.event, &trace->behavior.events[i]))
            return CORRUPT;
        const State *prev = &trace->frames[i - 1];
        const Header *x = &prev->h, *y = &s->h;
        if (x->version != y->version || x->created != y->created || x->id.pid != y->id.pid ||
            x->id.birth != y->id.birth || x->id.base != y->id.base || x->id.length != y->id.length)
            return STALE;
        if (x->version == 1) {
            if (x->size != y->size || x->end != y->end)
                return STALE;
        } else {
            Query q = {
                .type = yen_types + 4, .width = 4, .step = 4, .end = x->count, .op = CHANGED};
            if (!yen_diff(&q, true, &prev->set, &s->set, NULL, NULL))
                return STALE;
        }
    }
    return OK;
}
static int record(const Args *a, Work *w, const char *dir, const char *name, const Trace *trace) {
    const char *event = get(a, "event");
    size_t amount;
    if (!event || !includes(" earn spend idle unknown ", event) ||
        !number(a, "amount", 0, UINT32_MAX, &amount) ||
        (get(a, "amount") && (!amount || equal(event, "idle"))))
        return ARGS;
    if (!trace->count)
        return SESSION;
    if (trace->count == FRAME_LIMIT)
        return LIMIT;
    const State *last = &trace->frames[trace->count - 1];
    int e = capture(a, w, last, 0);
    if (e)
        return e;
    Checkpoint cp = {.slot = trace->count + 1};
    strcpy(cp.session, name);
    if (amount)
        snprintf(cp.event, sizeof cp.event, "%s_%" YEN_PRI_SIZE, event, amount);
    else
        strcpy(cp.event, event);
    char path[1050];
    behavior_path(path, dir, name, trace->count + 1);
    if (expired(w))
        return TIMEOUT;
    e = yen_checkpoint(path, &w->next, &cp);
    if (!e && !a->quiet)
        printf("\"frame\":%" YEN_PRI_SIZE ",\"retained\":%" YEN_PRI_SIZE
               ",\"expired\":%" YEN_PRI_SIZE,
               trace->count + 1, w->next.set.count, w->next.invalidated_candidates);
    return e;
}
static void suggest(const Trace *trace) {
    const Behavior *b = &trace->behavior;
    bool earned = false, spent = false, idle = false;
    for (size_t i = 1; i < trace->count; i++) {
        enum action action = b->events[i].action;
        earned |= action == EARN;
        spent |= action == SPEND;
        idle |= action == IDLE;
    }
    size_t tied =
        b->counts[SYNCHRONIZED] > b->counts[INVERSE] ? b->counts[SYNCHRONIZED] : b->counts[INVERSE];
    const char *next = "evidence_gap", *reason;
    if (!trace->count)
        reason = "missing_baseline";
    else if (trace->count == FRAME_LIMIT)
        reason = "retention_limit";
    else if (tied < 2)
        reason = "no_actionable_tie";
    else if (earned != spent) {
        next = earned ? "spend" : "earn";
        reason = "independent_change";
    } else if (!idle) {
        next = "idle";
        reason = "check_drift";
    } else
        reason = "indistinguishable";
    printf(",\"next\":\"%s\",\"reason\":\"%s\"", next, reason);
}
static int summarize(const Args *a, Trace *trace, Work *w) {
    size_t n = trace->count;
    const Candidates *frames[FRAME_LIMIT];
    for (size_t i = 0; i < n; i++)
        frames[i] = &trace->frames[i].set;
    Behavior *b = &trace->behavior;
    if (n >= 2 && !yen_group(frames, n, trace->frames[0].h.version >= 2, b))
        return STALE;
    if (expired(w))
        return TIMEOUT;
    if (a->quiet)
        return OK;
    if (n)
        coverage(&trace->frames[0], &trace->base);
    else
        printf("\"coverage\":\"missing\",\"retained\":0,\"excluded\":null");
    if (equal(a->cmd->name, "suggest")) {
        suggest(trace);
        return OK;
    }
    printf(",\"expired\":%" YEN_PRI_SIZE ",\"groups\":{",
           n ? frames[0]->count - frames[n - 1]->count : 0);
    const char *const labels[] = {"stable",  "increasing",   "decreasing",
                                  "inverse", "synchronized", "mixed"};
    for (size_t i = 0; i < BEHAVIOR_COUNT; i++)
        printf("%s\"%s\":%" YEN_PRI_SIZE, i ? "," : "", labels[i], b->counts[i]);
    printf("},\"events\":[");
    for (size_t i = 1; i < n; i++) {
        const Event *ev = &b->events[i];
        printf("%s{\"reported\":\"%s\"", i == 1 ? "" : ",", actions[ev->action]);
        if (ev->amount)
            printf(",\"amount\":%" PRIu32, ev->amount);
        printf(",\"up\":%" YEN_PRI_SIZE ",\"down\":%" YEN_PRI_SIZE ",\"support\":%" YEN_PRI_SIZE
               ",\"inverse\":%" YEN_PRI_SIZE ",\"contradictions\":%" YEN_PRI_SIZE "}",
               ev->up, ev->down, ev->support, ev->inverse, ev->contradictions);
    }
    printf("]");
    return OK;
}
static void print_check(Check check, size_t n, const char *uniqueness) {
    const char *labels[] = {"inconclusive", "consistent", "contradicted", "overflow"};
    printf("\"verdict\":\"%s\",\"fit_frames\":%" YEN_PRI_SIZE ",\"holdout\":%" YEN_PRI_SIZE
           ",\"uniqueness\":\"%s\"",
           labels[check.verdict], n - 1, n, uniqueness);
    if (check.frame)
        printf(",\"first_issue\":%" YEN_PRI_SIZE, check.frame);
}
static int missing_operand(const Args *a, const Trace *trace, Work *w,
                           const Candidates *const *frames, const Series *balance,
                           const Series *known, size_t known_id, bool missing_earned) {
    size_t n = trace->count, budget;
    if (!number(a, "candidates", CHECKPOINT_COUNT, CHECKPOINT_COUNT, &budget) || !budget)
        return ARGS;
    Series expected;
    Check check =
        yen_expected(trace->behavior.events, n, balance, known, missing_earned, &expected);
    if (check.verdict != CONSISTENT) {
        if (!a->quiet)
            print_check(check, n, "untested");
        return OK;
    }
    bool game = trace->frames[0].h.version >= 2;
    size_t ids[EXPLANATION_LIMIT], survivors = 0, failed = 0;
    size_t count = frames[0]->count < budget ? frames[0]->count : budget;
    for (size_t id = 1; id <= count; id++) {
        if (id % 128 == 0 && expired(w))
            return TIMEOUT;
        Series candidate;
        if (id == known_id || !yen_series(frames, n, game, id, &candidate))
            continue;
        Check fit =
            yen_relation(trace->behavior.events, n, balance, missing_earned ? &candidate : known,
                         missing_earned ? known : &candidate);
        if (fit.verdict != CONSISTENT) {
            if (fit.frame == n)
                failed++;
            continue;
        }
        if (survivors < EXPLANATION_LIMIT)
            ids[survivors] = id;
        survivors++;
    }
    if (expired(w))
        return TIMEOUT;
    if (a->quiet)
        return OK;
    size_t lost = frames[0]->count - frames[n - 1]->count;
    bool truncated = count < frames[0]->count;
    bool incomplete = truncated || lost || equal(trace->base.event, "partial");
    if (!survivors || incomplete)
        check.verdict = UNRESOLVED;
    print_check(check, n,
                survivors > 1              ? "tied"
                : incomplete || !survivors ? "unknown"
                                           : "within_capture");
    printf(",");
    coverage(&trace->frames[0], &trace->base);
    printf(",\"expired\":%" YEN_PRI_SIZE ",\"truncated\":%s,\"examined\":%" YEN_PRI_SIZE
           ",\"missing\":\"%s\",\"computed\":[",
           lost, truncated ? "true" : "false", count, missing_earned ? "earned" : "spent");
    for (size_t i = 0; i < n; i++)
        printf("%s%" PRId32, i ? "," : "", expected.value[i]);
    printf("],\"holdout_rejections\":%" YEN_PRI_SIZE ",\"survivors\":%" YEN_PRI_SIZE
           ",\"observed_ids\":[",
           failed, survivors);
    for (size_t i = 0; i < survivors && i < EXPLANATION_LIMIT; i++)
        printf("%s%" YEN_PRI_SIZE, i ? "," : "", ids[i]);
    printf("]");
    return OK;
}
static int relate(const Args *a, const Trace *trace, Work *w) {
    size_t n = trace->count, earned_id, spent_id;
    if (!n)
        return SESSION;
    Series balance, earned, spent;
    if (!yen_balances(get(a, "balance"), n, &balance) ||
        !number(a, "earned", 0, CHECKPOINT_COUNT, &earned_id) || (get(a, "earned") && !earned_id) ||
        !number(a, "spent", 0, CHECKPOINT_COUNT, &spent_id) || (get(a, "spent") && !spent_id) ||
        earned_id == spent_id || (earned_id && spent_id && get(a, "candidates")))
        return ARGS;
    const Candidates *frames[FRAME_LIMIT];
    for (size_t i = 0; i < n; i++)
        frames[i] = &trace->frames[i].set;
    bool game = trace->frames[0].h.version >= 2;
    if ((earned_id && !yen_series(frames, n, game, earned_id, &earned)) ||
        (spent_id && !yen_series(frames, n, game, spent_id, &spent)))
        return STALE;
    if (!earned_id || !spent_id)
        return missing_operand(a, trace, w, frames, &balance, earned_id ? &earned : &spent,
                               earned_id ? earned_id : spent_id, !earned_id);
    Check check = yen_relation(trace->behavior.events, n, &balance, &earned, &spent);
    if (expired(w))
        return TIMEOUT;
    if (!a->quiet)
        print_check(check, n, "untested");
    return OK;
}
static int discover(const Args *a, const Trace *trace, Work *w) {
    size_t n = trace->count, candidates, pairs;
    Series balance = {0};
    if (!number(a, "candidates", DISCOVERY_MAX, DISCOVERY_MAX, &candidates) || !candidates ||
        !number(a, "pairs", 4096, DISCOVERY_MAX, &pairs) || !pairs ||
        (n && !yen_balances(get(a, "balance"), n, &balance)))
        return ARGS;
    const Candidates *frames[FRAME_LIMIT] = {0};
    for (size_t i = 0; i < n; i++)
        frames[i] = &trace->frames[i].set;
    Discovery result;
    if (!yen_discover(frames, n, trace->frames[0].h.version >= 2, trace->behavior.events, &balance,
                      candidates, pairs, expired, w, &result))
        return LIMIT;
    if (expired(w))
        result.stop = DEADLINE;
    if (a->quiet)
        return OK;
    size_t lost = n ? frames[0]->count - frames[n - 1]->count : 0;
    bool complete = result.stop == SEARCH_DONE && !lost && equal(trace->base.event, "baseline");
    const char *stops[] = {"complete", "need_events", "candidate_limit", "pair_limit", "timeout"};
    if (n)
        coverage(&trace->frames[0], &trace->base);
    else
        printf("\"coverage\":\"missing\",\"retained\":0,\"excluded\":null");
    printf(",\"verdict\":\"%s\",\"uniqueness\":\"%s\",\"persistence\":\"unknown\",\"stop\":\"%s\","
           "\"truncated\":%s",
           complete && result.survivors ? "consistent" : "inconclusive",
           result.survivors > 1           ? "tied"
           : complete && result.survivors ? "within_capture"
                                          : "unknown",
           n ? stops[result.stop] : "missing_baseline",
           result.stop >= CANDIDATE_CAP ? "true" : "false");
    printf(",\"expired\":%" YEN_PRI_SIZE ",\"examined\":%" YEN_PRI_SIZE
           ",\"pairs_checked\":%" YEN_PRI_SIZE ",\"holdout_rejections\":%" YEN_PRI_SIZE ","
           "\"survivors\":%" YEN_PRI_SIZE ",\"explanations\":[",
           lost, result.examined, result.pairs, result.rejected, result.survivors);
    for (size_t i = 0; i < result.survivors && i < EXPLANATION_LIMIT; i++) {
        const Explanation *e = &result.examples[i];
        printf("%s{\"earned_id\":%" YEN_PRI_SIZE ",\"spent_id\":%" YEN_PRI_SIZE
               ",\"earned\":%" PRId32 ",\"spent\":%" PRId32 ",\"validation_balance\":%" PRId32
               ",\"validation_frame\":%" YEN_PRI_SIZE "}",
               i ? "," : "", e->earned_id, e->spent_id, e->earned, e->spent, e->validation, n);
    }
    printf("]");
    return OK;
}
static int behavior_command(const Args *a, Work *w, const char *dir, const char *name) {
    if (!number(a, "timeout", 5000, 60000, &w->timeout) || !w->timeout)
        return ARGS;
    Trace trace = {0};
    int e = read_trace(&trace, dir, name, w);
    if (!e) {
        const char *cmd = a->cmd->name;
        if (equal(cmd, "discover"))
            e = discover(a, &trace, w);
        else if (equal(cmd, "relate"))
            e = relate(a, &trace, w);
        else if (equal(cmd, "record"))
            e = record(a, w, dir, name, &trace);
        else
            e = summarize(a, &trace, w);
    }
    for (size_t i = 0; i < FRAME_LIMIT; i++) {
        free(trace.frames[i].set.bits);
        free(trace.frames[i].set.values);
    }
    return e;
}
static int forget(const Args *a, const char *dir, const char *name) {
    size_t removed = 0;
    for (size_t i = CHECKPOINT_SLOTS; i; i--) {
        char path[1050];
        Checkpoint cp;
        State s = {0};
        behavior_path(path, dir, name, i);
        int e = load_frame(path, name, i, &s, &cp);
        free(s.set.bits);
        free(s.set.values);
        if (e == UNAVAILABLE)
            continue;
        if (e)
            return e;
        e = yen_delete(path, true);
        if (e)
            return e;
        removed++;
    }
    if (!a->quiet)
        printf("\"removed\":%" YEN_PRI_SIZE, removed);
    return OK;
}
static int search(const Args *a, Work *w, const char *path, bool refine) {
    Query *q = &w->q;
    Source *s = &w->src;
    bool compare = equal(a->cmd->name, "compare");
    if (!refine) {
        if (!number(a, "start", 0, s->size, &q->start) ||
            !number(a, "end", s->size, s->size, &q->end) || q->start > q->end)
            return OFFSET;
        if (!number(a, "align", 1, YEN_MAX, &q->step) || !q->step)
            return ARGS;
    }
    if (equal(a->cmd->name, "aob")) {
        size_t max;
        if (!number(a, "max-pattern", YEN_PATTERN, YEN_PATTERN, &max) || !get(a, "pattern") ||
            !yen_pattern(get(a, "pattern"), true, &q->low) || q->low.size > max)
            return ARGS;
        q->aob = true;
        q->type = yen_types + 11;
        q->width = q->low.size;
    } else {
        int e = filter(a, q, refine || compare);
        if (e)
            return e;
    }
    if (compare) {
        if (!get(a, "previous") || q->op < CHANGED)
            return ARGS;
        int e = yen_load(get(a, "previous"), &w->previous, YEN_MAX);
        if (e)
            return e;
        if (w->previous.size != s->size)
            return STALE;
        q->previous = w->previous.data;
    }
    if (!number(a, "timeout", 0, 86400000, &w->timeout))
        return ARGS;
    if (w->timeout)
        q->cancel = expired;
    Buffer buffer = {s->data, s->size};
    Candidates *out = &w->next.set, *old = refine ? &w->old.set : NULL;
    if (!yen_scan(q, buffer, old, out, collect, w) || expired(w))
        return TIMEOUT;
    if (path) {
        if (out->count > MAX_STATE / q->width)
            return LIMIT;
        out->bits = calloc((s->size + 7) / 8 + 1, 1);
        out->values = malloc(out->count * q->width + 1);
        if (!out->bits || !out->values)
            return LIMIT;
        if (!yen_scan(q, buffer, old, out, NULL, w) || expired(w))
            return TIMEOUT;
        uint64_t stamp = (uint64_t)time(NULL);
        w->next.h = (Header){1,          refine ? w->old.h.created : stamp,
                             stamp,      yen_hash(s->data, s->size),
                             s->size,    (uint64_t)(q->type - yen_types),
                             q->width,   q->start,
                             q->end,     q->step,
                             q->big,     q->op,
                             out->count, s->id};
        if (expired(w))
            return TIMEOUT;
        if (equal(a->cmd->name, "health"))
            return health(a, w, true);
        int e = yen_store(path, &w->next, refine && !get(a, "as"));
        if (e)
            return e;
    }
    if (!a->quiet) {
        page(w, out->count);
        if (path && w->human)
            printf("\nSession: %s", get(a, "as") ? get(a, "as") : get(a, "session"));
        else if (path)
            printf(",\"session\":\"%s\"", get(a, "as") ? get(a, "as") : get(a, "session"));
    }
    return OK;
}
static int game_page(Work *w, const State *state) {
    const Location *locations = (const Location *)state->set.bits;
    for (size_t i = w->skip; i < state->set.count && w->used < w->limit; i++) {
        Row *row = w->rows + w->used++;
        row->offset = locations[i].address;
        if (!yen_format(&w->q, state->set.values + i * w->q.width, row->text))
            return CORRUPT;
    }
    page(w, state->set.count);
    if (w->human) {
        printf("\nPID: %" PRIu64 " (absolute addresses)", state->h.id.pid);
        return OK;
    }
    printf(",\"pid\":%" PRIu64 ",\"addressing\":\"absolute\"", state->h.id.pid);
    return OK;
}
static bool window_options(const Args *a, const char *key, Observation *o) {
    if (!number(a, key, 5000, OBSERVE_MAX_MS, &o->duration) ||
        !number(a, "interval", 100, 1000, &o->interval) || o->interval < OBSERVE_MIN_MS ||
        o->duration < o->interval)
        return false;
    return (o->duration + o->interval - 1) / o->interval < OBSERVE_MAX_SAMPLES;
}

static int observe(const Args *a, Work *w, uint64_t pid, const byte *expected, Observation *o) {
    char before[YEN_TEXT];
    if (w->old.set.count != 1)
        return AMBIGUOUS;
    if (!yen_format(&w->q, expected, before))
        return CORRUPT;
    int e = yen_game_observe(get(a, "game"), pid, &w->old, &w->q, expected, o);
    if (get(a, "verify-for")) {
        // A failed follow-up must not turn a verified edit into a retryable error.
        putchar(',');
        if (e)
            o->outcome = "inconclusive";
    } else {
        if (e)
            return e;
        printf("\"pid\":%" PRIu64 ",\"type\":\"%s\",", w->old.h.id.pid, w->q.type->name);
    }
    printf("\"observation\":{\"outcome\":\"%s\",\"samples\":%" YEN_PRI_SIZE ","
           "\"gaps\":%" YEN_PRI_SIZE ",\"elapsed_ms\":%" PRIu64,
           o->outcome, o->samples, o->gaps, o->elapsed);
    if (o->stable_for)
        printf(",\"stable_for_ms\":%" YEN_PRI_SIZE, o->stable_for);
    else
        printf(",\"expected\":\"%s\"", before);
    if (e)
        printf(",\"error_code\":\"%s\"", errors[e]);
    if (o->samples)
        printf(",\"observed\":\"%s\"", o->observed);
    putchar('}');
    return OK;
}

static int game_command(const Args *a, Work *w, const char *path, bool refine, bool editing) {
    Query *q = &w->q;
    uint64_t pid = 0;
    const char *game = get(a, "game");
    if (!game || !get(a, "session") || get(a, "input") || get(a, "base") || get(a, "length") ||
        get(a, "start") || get(a, "end") || get(a, "output") || get(a, "original") ||
        get(a, "offset") || (get(a, "source") && !equal(get(a, "source"), "runtime")) ||
        (get(a, "pid") && (!yen_number(get(a, "pid"), &pid) || !pid)))
        return ARGS;
    bool watching = includes(" watch wait ", a->cmd->name);
    if (editing || refine || watching) {
        if (w->old.h.version < 2)
            return SESSION;
        if (get(a, "type") || get(a, "endian") || get(a, "width"))
            return ARGS;
    } else {
        if (type_options(a, q) || q->type->kind == RAW || q->type->kind == YEN_BOOLEAN || q->big ||
            !number(a, "align", q->width, q->width, &q->step) ||
            (q->step != 1 && q->step != q->width))
            return ARGS;
    }
    if (equal(a->cmd->name, "context")) {
        Context guard;
        Pattern value;
        const char *relative = get(a, "relative");
        uint64_t delta;
        if (!relative || !yen_number(relative + (*relative == '-'), &delta) ||
            delta > CONTEXT_RADIUS || !yen_parse(q->type, false, get(a, "value"), &value) ||
            value.size != 4)
            return ARGS;
        guard.relative = *relative == '-' ? -(int32_t)delta : (int32_t)delta;
        if (!yen_valid_delta(guard.relative))
            return ARGS;
        memcpy(&guard.expected, value.data, 4);
        int e = yen_game_context(game, pid, &w->old, guard);
        if (!e)
            e = yen_store(path, &w->old, false);
        if (!e && !a->quiet)
            printf("\"session\":\"%s\",\"type\":\"%s\",\"total_matches\":1,\"guarded\":true",
                   get(a, "as"), q->type->name);
        return e;
    }
    if (refine && w->old.h.version == 4 && !equal(a->cmd->name, "health"))
        return UNSUPPORTED;
    if (watching) {
        Observation window = {.waiting = equal(a->cmd->name, "wait")};
        if (!window_options(a, window.waiting ? "timeout" : "duration", &window))
            return ARGS;
        if (get(a, "stable-for")) {
            if (get(a, "value") || get(a, "changed") || get(a, "increased") ||
                get(a, "decreased") ||
                !number(a, "stable-for", 0, window.duration, &window.stable_for) ||
                window.stable_for < window.interval)
                return ARGS;
            q->op = SAME;
        } else if (filter(a, q, true))
            return ARGS;
        const byte *expected = q->op == EQ ? q->low.data : w->old.set.values;
        return observe(a, w, pid, expected, &window);
    }
    if (editing) {
        bool restore = equal(a->cmd->name, "restore"), dry = get(a, "dry-run") != NULL;
        Observation window = {0};
        if (get(a, "verify-for") && (dry || a->quiet || !window_options(a, "verify-for", &window)))
            return ARGS;
        Pattern expected, replacement;
        if (!yen_parse(q->type, false, get(a, "expect"), &expected))
            return ARGS;
        if (w->old.set.count != 1)
            return AMBIGUOUS;
        if (restore) {
            replacement.size = q->width;
            memcpy(replacement.data, w->old.set.values, q->width);
        } else {
            if (!yen_parse(q->type, false, get(a, "value"), &replacement))
                return ARGS;
            if (memcmp(w->old.set.values, expected.data, q->width))
                return MISMATCH;
        }
        char before[YEN_TEXT], after[YEN_TEXT];
        if (!yen_format(q, expected.data, before) || !yen_format(q, replacement.data, after))
            return CORRUPT;
        EditReceipt receipt;
        Propagation report = {.window = window};
        const char *peers = get(a, "peers");
        int e;
        if (peers) {
            size_t slot;
            if (!number(a, "peer-slot", 0, CHECKPOINT_SLOTS, &slot) || !slot)
                return ARGS;
            char group_path[1050];
            Checkpoint cp = {0};
            const char *dir = get(a, "dir");
            e = read_slot(group_path, dir ? dir : ".", peers, slot, &w->next, &cp);
            if (e)
                return e;
            e = yen_game_propagate(game, pid, &w->old, &w->next, &expected, &replacement, dry,
                                   get(a, "authorize-propagation") != NULL, &receipt, &report);
        } else
            e = yen_game_edit(game, pid, &w->old, &expected, &replacement, dry, restore, &receipt);
        if (e) {
            if (receipt.attempted && !a->quiet)
                printf("\"mutation\":\"uncertain\",\"requested_bytes\":%" YEN_PRI_SIZE
                       ",\"bytes_reported\":%" YEN_PRI_SIZE,
                       q->width, receipt.reported);
            return e;
        }
        if (!a->quiet && !a->json && !peers && !get(a, "verify-for")) {
            printf("PID %" PRIu64 " (%s): %s -> %s (%s)", w->old.h.id.pid, q->type->name, before,
                   after, dry ? "preview" : "verified");
            return OK;
        }
        if (!a->quiet)
            printf("\"pid\":%" PRIu64
                   ",\"type\":\"%s\",\"original\":\"%s\",\"value\":\"%s\",\"verified\":%s",
                   w->old.h.id.pid, q->type->name, before, after, dry ? "false" : "true");
        if (peers) {
            const Observation *o = &report.window;
            printf(",\"propagation\":{\"target\":%" YEN_PRI_SIZE ",\"count\":%" YEN_PRI_SIZE
                   ",\"outcome\":\"%s\","
                   "\"samples\":%" YEN_PRI_SIZE ",\"gaps\":%" YEN_PRI_SIZE
                   ",\"elapsed_ms\":%" PRIu64,
                   report.target, w->next.set.count, dry ? "preview" : o->outcome, o->samples,
                   o->gaps, o->elapsed);
            if (report.error)
                printf(",\"error_code\":\"%s\"", errors[report.error]);
            printf(",\"rows\":[");
            for (size_t i = 0; o->samples && i < w->next.set.count; i++) {
                printf("%s{\"candidate\":%" YEN_PRI_SIZE ",\"matched_last\":%s", i ? "," : "",
                       i + 1, report.last[i] ? "true" : "false");
                if (report.seen[i])
                    printf(",\"first_ms\":%" PRIu64, report.first_ms[i]);
                putchar('}');
            }
            printf("]}");
            return OK;
        }
        if (window.duration) {
            q->op = CHANGED;
            return observe(a, w, pid, replacement.data, &window);
        }
        return OK;
    }
    if (filter(a, q, refine) || !number(a, "timeout", 0, 86400000, &w->timeout))
        return ARGS;
    if (w->timeout)
        q->cancel = expired;
    State selected;
    const State *prior = refine ? &w->old : NULL;
    size_t ordinal = 0;
    if (get(a, "candidate")) {
        if (!prior || !pid || !get(a, "unchanged") || q->op != SAME || w->skip || !w->limit ||
            !number(a, "candidate", 0, prior->set.count, &ordinal) || !ordinal)
            return ARGS;
        // Borrow one checkpoint row without changing ownership or the saved restore point.
        selected = *prior;
        selected.set.bits += (ordinal - 1) * sizeof(Location);
        selected.set.values += (ordinal - 1) * q->width;
        selected.set.count = selected.h.count = 1;
        prior = &selected;
    }
    int e = w->restart ? yen_restart_game(game, w->restart, q, &w->next, w)
                       : yen_game(game, pid, q, prior, &w->next, w);
    if (e)
        return e;
    if (expired(w))
        return TIMEOUT;
    if (ordinal) {
        if (w->next.invalidated_candidates)
            return STALE;
        if (w->next.set.count != 1 || memcmp(prior->set.values, w->next.set.values, q->width))
            return MISMATCH;
    }
    if (get(a, "as") && w->old.set.count && w->next.invalidated_candidates == w->old.set.count)
        return STALE;
    if (equal(a->cmd->name, "health"))
        return health(a, w, true);
    e = yen_store(path, &w->next, refine && !get(a, "as"));
    if (e || a->quiet)
        return e;
    if (w->human) {
        printf("Session: %s\n", get(a, "as") ? get(a, "as") : get(a, "session"));
        if (refine)
            printf("Invalidated: %" YEN_PRI_SIZE "\n", w->next.invalidated_candidates);
        if (ordinal)
            printf("Candidate: %" YEN_PRI_SIZE "\n", ordinal);
        return game_page(w, &w->next);
    }
    if (refine)
        printf("\"invalidated_candidates\":%" PRIu64 ",", (uint64_t)w->next.invalidated_candidates);
    if (get(a, "as"))
        printf("\"session\":\"%s\",", get(a, "as"));
    if (ordinal)
        printf("\"candidate\":%" YEN_PRI_SIZE ",", ordinal);
    return game_page(w, &w->next);
}

static int run(const Args *a, Work *w) {
    const char *cmd = a->cmd->name, *dir = get(a, "dir"), *name = get(a, "session");
    if (!dir)
        dir = ".";
#ifdef _WIN32
    for (int i = 0; i < a->count; i++) {
        if (!includes(" input previous original output dir ", a->key[i]))
            continue;
        const char *path = a->val[i];
        if (strspn(path, "/\\") >= 2 || strchr(path + (path[1] == ':' ? 2 : 0), ':'))
            return ARGS;
    }
#endif
    if (strlen(dir) > 980 ||
        strspn(dir, " -_./\\:abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") !=
            strlen(dir))
        return ARGS;
    if (a->help || equal(cmd, "help")) {
        if (!a->json) {
            if (a->quiet)
                return OK;
            if (equal(cmd, "help")) {
                puts("yen " YEN_VERSION " | use yen COMMAND --help for options");
                puts("  --interactive [--no-color] (guided searches, active session and undo)");
                puts("  first-scan = scan, next-scan = refine; 4bytes = i32, float = f32, double = "
                     "f64");
                puts("  --persistent (tab-separated requests on stdin, JSON lines on stdout)");
                for (size_t i = 1; i < sizeof commands / sizeof *commands; i++)
                    printf("  %s%s\n",
                           includes(SESSION_COMMANDS, commands[i].name) ? "session " : "",
                           commands[i].name);
            } else {
                printf("yen %s%s [--json | --quiet]\nOptions:",
                       includes(SESSION_COMMANDS, cmd) ? "session " : "", cmd);
                const char *option = a->cmd->options;
                while (*option) {
                    option += strspn(option, " ");
                    size_t n = strcspn(option, " ");
                    if (n)
                        printf(" --%.*s", (int)n, option);
                    option += n;
                }
            }
            return OK;
        }
        if (!a->quiet) {
            printf("\"usage\":\"yen %s%s [--json | --quiet] %s\"",
                   includes(SESSION_COMMANDS, cmd) ? "session " : "", cmd, a->cmd->options);
            if (equal(cmd, "help")) {
                printf(",");
                capabilities(a, dir);
            }
        }
        return OK;
    }
    if (equal(cmd, "version")) {
        if (!a->quiet && !a->json)
            printf("yen " YEN_VERSION);
        else if (!a->quiet)
            printf("\"version\":\"" YEN_VERSION "\"");
        return OK;
    }
    if (includes(" doctor capabilities ", cmd)) {
        if (!a->quiet)
            capabilities(a, dir);
        return OK;
    }
    if (equal(cmd, "list"))
        return yen_list(dir, a->quiet);
    if (includes(" baseline forget record groups suggest relate discover ", cmd)) {
        if (!name || !yen_name(name))
            return ARGS;
        if (includes(" record groups suggest relate discover ", cmd))
            return behavior_command(a, w, dir, name);
        return equal(cmd, "forget") ? forget(a, dir, name) : baseline(a, w, dir, name);
    }
    if (get(a, "candidate") && !get(a, "game"))
        return ARGS;
    const char *branch = get(a, "as");
    if (equal(cmd, "context") &&
        (!branch || !yen_name(branch) || equal(name, branch) || !get(a, "game")))
        return ARGS;
    if (equal(cmd, "fork") &&
        (!branch || !yen_name(branch) || equal(name, branch) || !get(a, "slot")))
        return ARGS;
    bool checking = equal(cmd, "health"), comparing = equal(cmd, "diff");
    bool refine = checking || branch || equal(cmd, "refine"), matches = equal(cmd, "matches"),
         show = equal(cmd, "show"), del = equal(cmd, "delete");
    if (get(a, "peers") || get(a, "peer-slot") || get(a, "authorize-propagation")) {
        if (!get(a, "game") || !get(a, "pid") || !get(a, "peers") || !yen_name(get(a, "peers")) ||
            !get(a, "peer-slot") || a->quiet ||
            (!!get(a, "dry-run") == !!get(a, "authorize-propagation")) ||
            (!get(a, "dry-run") && !get(a, "verify-for")))
            return ARGS;
    }
    bool editing = equal(cmd, "write") || equal(cmd, "restore");
    if (editing && ((get(a, "interval") && !get(a, "verify-for")) ||
                    (get(a, "verify-for") && !get(a, "game"))))
        return ARGS;
    if (editing && !get(a, "game") && (equal(get(a, "source"), "runtime") || name || get(a, "dir")))
        return ARGS;
    bool watching = includes(" watch wait ", cmd);
    if (watching && (!get(a, "game") || a->quiet))
        return ARGS;
    bool checkpoint = equal(cmd, "checkpoint");
    size_t slot;
    if (!number(a, "slot", 0, CHECKPOINT_SLOTS, &slot) ||
        ((checkpoint || comparing || get(a, "slot")) && !slot))
        return ARGS;
    bool existing = equal(cmd, "history") || comparing || checkpoint || watching || refine ||
                    matches || show || del || (editing && get(a, "game"));
    if ((existing && !name) || (name && !yen_name(name)) || (get(a, "dir") && !name))
        return ARGS;
    char path[1050];
    if (name)
        snprintf(path, sizeof path, "%s/yen-%s.yen", dir, name);
    if (!number(a, "skip", 0, YEN_MAX, &w->skip) || !number(a, "limit", 20, PAGE_MAX, &w->limit))
        return ARGS;
    w->rows = calloc(w->limit + 1, sizeof(Row));
    if (!w->rows)
        return LIMIT;
    Query *q = &w->q;
    Header *h = &w->old.h;
    if (existing) {
        Checkpoint cp = {0};
        int e;
        if (slot && !checkpoint) {
            e = read_slot(path, dir, name, slot, &w->old, &cp);
        } else
            e = yen_fetch(path, &w->old);
        if (e)
            return e;
        if (checkpoint) {
            const char *event = get(a, "event");
            if (event && !yen_name(event))
                return ARGS;
            cp.slot = slot;
            strcpy(cp.session, name);
            if (event)
                strcpy(cp.event, event);
            snprintf(path, sizeof path, "%s/yen-%s.%" YEN_PRI_SIZE ".yen", dir, name, slot);
            e = yen_checkpoint(path, &w->old, &cp);
            if (!e && !a->quiet)
                printf("\"session\":\"%s\",\"slot\":%" YEN_PRI_SIZE ",\"total_matches\":%" PRIu64,
                       name, slot, h->count);
            return e;
        }
        if (del) {
            if ((e = yen_delete(path, slot != 0)))
                return e;
            if (!a->quiet)
                printf("\"deleted\":true");
            return OK;
        }
        if (branch)
            snprintf(path, sizeof path, "%s/yen-%s.yen", dir, branch);
        q->type = yen_types + h->type;
        q->width = h->width;
        q->big = h->big != 0;
        q->start = h->start;
        q->end = h->end;
        q->step = h->step;
        if (comparing)
            return diff(a, w, dir, name, slot);
        if (equal(cmd, "history"))
            return history(a, w, dir, name);
        if (checking && !get(a, "game") && !get(a, "input") && !get(a, "source") &&
            !get(a, "pid") && !get(a, "base") && !get(a, "length") && !get(a, "timeout"))
            return health(a, w, false);
        if (show && !a->json && !a->quiet) {
            printf("Session: %s (%s)\nSaved matches: %" PRIu64
                   " | Filter: %s | Alignment: %" PRIu64,
                   name, q->type->name, h->count, yen_ops[h->op], h->step);
            if (h->version >= 2)
                printf("\nGame PID: %" PRIu64 " | Birth: %" PRIu64 "%s", h->id.pid, h->id.birth,
                       h->version == 4 ? " (guarded)" : "");
            else
                printf("\n%s: [%" PRIu64 ", %" PRIu64 ") | Fingerprint: %016" PRIx64
                       "\nCreated: %" PRIu64 " | Updated: %" PRIu64,
                       h->id.pid ? "Runtime" : "Dump", h->start, h->end, h->hash, h->created,
                       h->updated);
            return OK;
        }
        if (show && h->version >= 2) {
            if (!a->quiet && h->version == 4)
                printf("\"guarded\":true,");
            if (!a->quiet)
                printf("\"session\":\"%s\",\"type\":\"%s\",\"total_matches\":%" PRIu64
                       ",\"source\":\"game\",\"pid\":%" PRIu64 ",\"birth\":\"%" PRIu64
                       "\",\"op\":\"%s\",\"align\":%" PRIu64,
                       name, q->type->name, h->count, h->id.pid, h->id.birth, yen_ops[h->op],
                       h->step);
            return OK;
        }
        if (show) {
            if (!a->quiet)
                printf("\"session\":\"%s\",\"type\":\"%s\",\"total_matches\":%" PRIu64
                       ",\"source\":\"%s\","
                       "\"fingerprint\":\"%016" PRIx64 "\",\"created\":%" PRIu64
                       ",\"updated\":%" PRIu64 ",\"op\":\"%s\",\"align\":%" PRIu64
                       ",\"start\":%" PRIu64 ",\"end\":%" PRIu64,
                       name, q->type->name, h->count, h->id.pid ? "runtime" : "dump", h->hash,
                       h->created, h->updated, yen_ops[h->op], h->step, h->start, h->end);
            return OK;
        }
        if (matches && h->version >= 2)
            return a->quiet ? OK : game_page(w, &w->old);
        if (matches) {
            for (size_t i = q->start; i < q->end && w->used < w->limit; i += q->step)
                if (yen_selected(&w->old.set, i) &&
                    !collect(w, i, w->old.set.values + w->seen * q->width))
                    return CORRUPT;
            if (!a->quiet)
                page(w, w->old.set.count);
            return OK;
        }
    }
    Source *s = &w->src;
    if (get(a, "game"))
        return game_command(a, w, path, refine, editing);
    if (refine && h->version >= 2)
        return ARGS;
    int e = acquire(a, s, refine ? &h->id : NULL, YEN_MAX);
    if (e)
        return e;
    if (refine && h->size != s->size)
        return STALE;
    if (equal(cmd, "inspect")) {
        if (!a->quiet)
            printf("\"kind\":\"%s\",\"size\":%" PRIu64 ",\"fingerprint\":\"%016" PRIx64
                   "\",\"readable\":true,\"writable\":false,\"snapshot\":true,\"birth\":\"%" PRIu64
                   "\"",
                   s->id.pid ? "runtime" : "dump", (uint64_t)s->size, yen_hash(s->data, s->size),
                   s->id.birth);
        return OK;
    }
    if (equal(cmd, "snapshot")) {
        if (!get(a, "output"))
            return ARGS;
        if ((e = yen_save(get(a, "output"), s)))
            return e;
        if (!a->quiet)
            printf("\"verified\":true,\"size\":%" PRIu64, (uint64_t)s->size);
        return OK;
    }
    if (!refine && !equal(cmd, "aob") && (e = type_options(a, q)))
        return e;
    if (includes(" read write restore ", cmd))
        return edit(a, w);
    return search(a, w, name ? path : NULL, refine);
}
enum { MAX_LINE = 16384, MAX_ARGS = 96 };
typedef struct {
    char name[49], game[MAX_LINE + 1], pid[21];
    State prior;
    uint64_t expected;
    Header active;
    bool color, terminal;
    Row single;
} Console;

static void console_matches(Console *console, const State *state) {
    const Header *h = &state->h;
    console->active = *h;
    if (h->count != 1)
        return;
    Row *row = &console->single;
    if (h->version >= 2)
        row->offset = ((const Location *)state->set.bits)->address;
    else {
        size_t offset = h->start;
        while (offset < h->end && !state->set.bits[offset / 8])
            offset = (offset / 8 + 1) * 8;
        while (offset < h->end && !yen_selected(&state->set, offset))
            offset++;
        row->offset = offset;
    }
    Query q = {.type = yen_types + h->type, .width = h->width, .big = h->big != 0};
    if (!yen_format(&q, state->set.values, row->text))
        strcpy(row->text, "invalid");
}

static const char *tint(const Console *console, const char *code) {
    return console && console->color ? code : "";
}

static void hint(const Console *console) {
    if (!console->name[0])
        puts("Start with first-scan or use NAME to resume a saved session.");
    else if (!console->active.count)
        puts(console->prior.h.version
                 ? "No matches. Try undo or start a new search."
                 : "No matches. Check the type and value, then start a new search.");
    else if (console->active.count == 1)
        puts("One candidate. Confirm it follows another change before relying on it.");
    else if (console->game[0])
        puts("Change the value in the game, then enter a number, changed or decreased.");
    else if (console->active.version >= 2)
        puts("Reconnect with next-scan --game Game.exe and a filter.");
    else if (console->active.id.pid)
        puts("Repeat the runtime range with next-scan and a filter.");
    else
        puts("Try decreased --input FILE with the next snapshot.");
}

static void feedback(const Console *console, const State *next) {
    const State *old = &console->prior;
    uint64_t removed = old->h.count - next->h.count;
    printf("\n%" PRIu64 " filtered out, %" YEN_PRI_SIZE " invalidated, %s%" PRIu64 " remaining%s",
           removed - next->invalidated_candidates, next->invalidated_candidates,
           tint(console, "\033[36m"), next->h.count, tint(console, "\033[0m"));
    if (next->h.count != 1)
        return;
    size_t index = 0, offset = console->single.offset;
    if (old->h.version >= 2) {
        const Location *locations = (const Location *)old->set.bits;
        while (index < old->set.count && locations[index].address != offset)
            index++;
    } else {
        for (size_t i = 0; i < offset / 8; i++)
            for (unsigned bits = old->set.bits[i]; bits; bits &= bits - 1)
                index++;
        for (size_t i = offset - offset % 8; i < offset; i++)
            if (yen_selected(&old->set, i))
                index++;
    }
    Query q = {.type = yen_types + old->h.type, .width = old->h.width, .big = old->h.big != 0};
    char previous[YEN_TEXT];
    if (index < old->set.count && yen_format(&q, old->set.values + index * q.width, previous))
        printf("\n0x%" PRIx64 " | Previous: %s | Current: %s%s%s", (uint64_t)offset, previous,
               tint(console, "\033[32m"), console->single.text, tint(console, "\033[0m"));
}

static void clear_undo(Console *console) {
    free(console->prior.set.bits);
    free(console->prior.set.values);
    console->prior = (State){0};
}

static int console_options(Console *console, Args *a, const char *cmd) {
    if (a->json || a->quiet || get(a, "dir") || !includes(" scan refine matches show help ", cmd))
        return ARGS;
    if (a->help || equal(cmd, "help"))
        return OK;
    if (a->count + 3 > MAX_OPTIONS)
        return ARGS;
    if (!get(a, "session")) {
        if (!console->name[0])
            return SESSION;
        a->key[a->count] = "session";
        a->val[a->count++] = console->name;
    }
    if (equal(cmd, "refine") && console->game[0] && equal(get(a, "session"), console->name) &&
        !get(a, "game") && !get(a, "input") && !get(a, "source") && !get(a, "base") &&
        !get(a, "length")) {
        a->key[a->count] = "game";
        a->val[a->count++] = console->game;
        if (!get(a, "pid")) {
            a->key[a->count] = "pid";
            a->val[a->count++] = console->pid;
        }
    }
    return OK;
}

static int execute(int argc, char **argv, Console *console) {
    Args a = {0};
    Work w = {0};
    w.start = now();
    if (console && argc >= 2 && equal(argv[1], "restart")) {
        w.restart = &console->active.id;
        argv[1] = "scan";
    }
    bool selecting = console && argc == 3 && equal(argv[1], "use") && yen_name(argv[2]);
    char *show[] = {"yen", "session", "show", "--session", selecting ? argv[2] : NULL};
    int e = selecting ? parse(&a, 5, show) : parse(&a, argc, argv);
    const char *cmd = a.cmd ? a.cmd->name : "invalid";
    if (console) {
        if (!e)
            e = console_options(console, &a, cmd);
        a.json = false;
    }
    w.human = !a.json && includes(" scan refine matches compare aob fork ", cmd);
    if (a.json)
        printf("{\"schema_version\":1,\"command\":\"%s\",", cmd);
    if (!e) {
        if (a.json)
            printf("\"result\":{");
        e = run(&a, &w);
        if (!e && selecting) {
            if (!equal(console->name, argv[2])) {
                clear_undo(console);
                console->game[0] = 0;
                strcpy(console->name, argv[2]);
            }
            console_matches(console, &w.old);
        }
        if (!e && console && !a.help && includes(" scan refine ", cmd)) {
            console_matches(console, &w.next);
            const char *name = get(&a, "session");
            clear_undo(console);
            if (name != console->name)
                strcpy(console->name, name);
            const char *game = get(&a, "game");
            if (game != console->game)
                snprintf(console->game, sizeof console->game, "%s", game ? game : "");
            snprintf(console->pid, sizeof console->pid, "%" PRIu64, w.next.h.id.pid);
            if (equal(cmd, "refine")) {
                console->expected = yen_state_checksum(&w.next);
                console->prior = w.old;
                w.old = (State){0};
                feedback(console, &w.next);
            }
            putchar('\n');
            hint(console);
        }

        if (a.json)
            printf("},");
    }
    if (a.json) {
        printf("\"ok\":%s", e ? "false" : "true");
        if (e)
            printf(",\"error\":{\"code\":\"%s\",\"message\":\"%s\",\"retryable\":%s}", errors[e],
                   advice[e], e == TIMEOUT || e == UNAVAILABLE ? "true" : "false");
        puts("}");
    } else if (e) {
        fprintf(stderr, "%s%s: %s%s\n", tint(console, "\033[31m"), errors[e], advice[e],
                tint(console, "\033[0m"));
        if (console && e == STALE)
            puts("Check the source. After a game restart, use first-scan with a new session name.");
        else if (console && e == SESSION)
            puts("Use sessions to check saved names. A new scan requires an unused name.");
    } else if (!a.quiet)
        putchar('\n');
    free(w.rows);
    free(w.src.data);
    free(w.previous.data);
    free(w.old.set.bits);
    free(w.old.set.values);
    free(w.next.set.bits);
    free(w.next.set.values);
    return fflush(stdout) || ferror(stdout) ? INCOMPLETE : e;
}
#ifndef YEN_FUZZ
static int undo(Console *console) {
    if (!console->prior.h.version)
        return SESSION;
    char path[64];
    snprintf(path, sizeof path, "./yen-%s.yen", console->name);
    State current = {0};
    int e = yen_fetch(path, &current);
    if (!e && yen_state_checksum(&current) != console->expected)
        e = STALE;
    free(current.set.bits);
    free(current.set.values);
    if (!e)
        e = yen_store(path, &console->prior, true);
    if (!e) {
        console_matches(console, &console->prior);
        clear_undo(console);
        puts("Restored the previous search. Use matches to see saved values.");
        hint(console);
    }
    return e;
}

static void print_session(void *ctx, const char *name) {
    Console *console = ctx;
    printf("%s %s\n", equal(name, console->name) ? "*" : " ", name);
}

static void status(const Console *console) {
    if (console->name[0]) {
        const Header *h = &console->active;
        printf("Session: %s | Type: %s | Filter: %s | Saved matches: %" PRIu64 "\n", console->name,
               yen_types[h->type].name, yen_ops[h->op], h->count);
        if (h->version >= 2)
            printf("Game: %s | PID: %" PRIu64 "\n",
                   console->game[0] ? console->game : "not selected", h->id.pid);
        else
            printf("Source: %s\n", h->id.pid ? "runtime range" : "file");
        if (h->count == 1)
            printf("Saved: 0x%" PRIx64 " = %s\n", (uint64_t)console->single.offset,
                   console->single.text);
        printf("Undo: %s\n", console->prior.h.version ? "available" : "unavailable");
    }
    hint(console);
}

static void restart(Console *console, int count, char **args) {
    const Header *h = &console->active;
    bool game = console->game[0] != 0;
    if (!console->name[0] ||
        (game ? count != 4 : count != 6 || !equal(args[4], "--input") || h->id.pid) ||
        !yen_name(args[2]) || equal(console->name, args[2])) {
        fputs(
            "Use restart NEW_NAME VALUE for a selected game or add --input FILE for a snapshot.\n",
            stderr);
        return;
    }
    char align[21], width[21];
    snprintf(align, sizeof align, "%" PRIu64, h->step);
    snprintf(width, sizeof width, "%" PRIu64, h->width);
    char *scan[] = {"yen",
                    "restart",
                    "--session",
                    args[2],
                    "--type",
                    (char *)yen_types[h->type].name,
                    "--value",
                    args[3],
                    "--align",
                    align,
                    game ? "--game" : "--input",
                    game ? console->game : args[5],
                    NULL,
                    NULL};
    int n = 12;
    if (h->big) {
        scan[n++] = "--endian";
        scan[n++] = "big";
    } else if (!yen_types[h->type].size) {
        scan[n++] = "--width";
        scan[n++] = width;
    }
    execute(n, scan, console);
}

#define RELATIVE_FILTERS " changed unchanged decreased increased "
static bool console_line(Console *console, char *line) {
    char *args[MAX_ARGS + 3] = {"yen"};
    int count = 1;
    for (;;) {
        line += strspn(line, " \t");
        if (!*line)
            break;
        if (count == MAX_ARGS + 1)
            goto invalid;
        bool quoted = *line == '"';
        if (quoted)
            line++;
        args[count++] = line;
        line += strcspn(line, quoted ? "\"" : " \t\"");
        if (quoted) {
            if (!*line || (line[1] && line[1] != ' ' && line[1] != '\t'))
                goto invalid;
        } else if (*line == '"')
            goto invalid;
        if (*line)
            *line++ = 0;
    }
    if (count == 1)
        return true;
    if (count == 2 && equal(args[1], "exit"))
        return false;
    if (count == 2 && equal(args[1], "help")) {
        puts("first-scan --session hp --game Game.exe --type 4bytes --value 100\n"
             "next-scan --value 75 | 75 | changed | unchanged | decreased | increased\n"
             "For snapshots, supply --input FILE on each search.\n"
             "matches | status | sessions | use NAME | undo | restart NEW_NAME VALUE\n"
             "Up/Down: history | Tab: complete | clear | exit");
        hint(console);
    } else if (count == 2 && equal(args[1], "status")) {
        status(console);
    } else if (count == 2 && equal(args[1], "sessions")) {
        puts("Saved sessions (* active):");
        int e = yen_visit_sessions(".", print_session, console);
        if (e)
            fprintf(stderr, "%s: %s\n", errors[e], advice[e]);
    } else if (count == 2 && equal(args[1], "clear")) {
        if (console->terminal)
            fputs("\033[2J\033[H", stdout);
    } else if (equal(args[1], "restart")) {
        restart(console, count, args);
    } else if (includes(RELATIVE_FILTERS, args[1]) ||
               (*args[1] && strchr("0123456789+-.", *args[1]) && strncmp(args[1], "--", 2))) {
        bool relative = includes(RELATIVE_FILTERS, args[1]);
        memmove(args + 3, args + 1, (size_t)(count - 1) * sizeof *args);
        args[1] = "refine";
        args[2] = relative ? "--op" : "--value";
        execute(count + 2, args, console);
    } else if (count == 2 && equal(args[1], "undo")) {
        int e = undo(console);
        if (e)
            fprintf(stderr, "%s: Cannot undo this search.\n", errors[e]);
    } else
        execute(count, args, console);
    return true;
invalid:
    fputs("Invalid arguments or double quotes.\n", stderr);
    return true;
}

#include "terminal.h"

static int persistent(Console *console) {
#ifdef _WIN32
    // Text mode treats Ctrl-Z as EOF and can silently truncate a request.
    if (_setmode(_fileno(stdin), _O_BINARY) == -1)
        return IO;
#endif
    if (console) {
        puts("yen search console | help for examples | exit to quit");
        Terminal term = {0};
        console->terminal = terminal_start(&term);
        if (console->terminal) {
            int result = terminal_loop(console, &term);
            int restored = terminal_stop(&term);
            return result ? result : restored;
        }
        console->color = false;
    }
    char line[MAX_LINE + 1];
    for (;;) {
        if (console) {
            prompt(console);
            if (fflush(stdout))
                return INCOMPLETE;
        }
        size_t length = 0;
        bool invalid = false;
        int c;
        while ((c = getchar()) != EOF && c != '\n') {
            if (length == MAX_LINE || (c < ' ' && c != '\t' && c != '\r'))
                invalid = true;
            else
                line[length++] = (char)c;
        }
        if (c == EOF)
            return ferror(stdin) || invalid || length ? INCOMPLETE : OK;
        if (length && line[length - 1] == '\r')
            length--;
        line[length] = 0;
        if (console) {
            if (invalid || strchr(line, '\r'))
                fputs("Invalid or oversized line.\n", stderr);
            else if (!console_line(console, line))
                return OK;
            continue;
        }
        char *args[MAX_ARGS + 2] = {"yen", "--json"};
        int count = 2;
        char *field = line;
        while (!invalid) {
            char *tab = strchr(field, '\t');
            if (tab)
                *tab = 0;
            if (!*field || strchr(field, '\r') || count == MAX_ARGS + 2) {
                invalid = true;
                break;
            }
            args[count++] = field;
            if (!tab)
                break;
            field = tab + 1;
        }
        if (invalid) {
            args[2] = "";
            count = 3;
        }
        execute(count, args, NULL);
        if (ferror(stdout))
            return INCOMPLETE;
    }
}

static int dispatch(int argc, char **argv) {
    if ((argc == 2 && equal(argv[1], "--interactive")) ||
        (argc == 3 && ((equal(argv[1], "--interactive") && equal(argv[2], "--no-color")) ||
                       (equal(argv[2], "--interactive") && equal(argv[1], "--no-color"))))) {
        Console console = {.color = argc == 2 && !getenv("NO_COLOR")};
        int e = persistent(&console);
        clear_undo(&console);
        return e;
    }
    if (argc == 2 && equal(argv[1], "--persistent"))
        return persistent(NULL);
    return execute(argc, argv, NULL);
}

int main(int argc, char **argv) {
#ifdef _WIN32
    wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!wide)
        return INTERNAL;
    argv = calloc((size_t)argc + 1, sizeof *argv);
    if (!argv) {
        LocalFree(wide);
        return LIMIT;
    }
    int i = 0;
    for (; i < argc; i++) {
        int n =
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide[i], -1, NULL, 0, NULL, NULL);
        if (!n || !(argv[i] = malloc((size_t)n)))
            break;
        WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, argv[i], n, NULL, NULL);
    }
    int code = ARGS;
    if (i == argc)
        code = dispatch(argc, argv);
    while (i)
        free(argv[--i]);
    free(argv);
    LocalFree(wide);
    return code;
#else
    return dispatch(argc, argv);
#endif
}
#endif
