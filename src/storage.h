#ifndef YEN_STORAGE_H
#define YEN_STORAGE_H
#include "core.h"
#include <stdio.h>
enum {
    OK,
    IO,
    ARGS,
    UNAVAILABLE,
    DENIED,
    OFFSET,
    MISMATCH,
    SESSION,
    TIMEOUT,
    UNSUPPORTED,
    INTERNAL,
    CORRUPT,
    LIMIT,
    STALE,
    INCOMPLETE,
    VERIFY
};
enum { MAX_STATE = 268435456, MAX_LIVE = 16777216 };
typedef struct {
    uint64_t pid, base, length, birth;
} Identity;
typedef struct {
    byte *data;
    size_t size;
    Identity id;
} Source;
typedef struct {
    uint64_t version, created, updated, hash, size, type, width, start, end, step, big, op, count;
    Identity id;
} Header;
typedef struct {
    Header h;
    Candidates set;
    Context guard;
    size_t invalidated_candidates, candidate_limit;
} State;
// Version 3 reuses the redundant image hash word. The image identity remains in id.base.
static inline uint64_t yen_expired_total(const Header *h) { return h->version >= 3 ? h->hash : 0; }
enum { GAME_MAX = 4194304, AMBIGUOUS = 16 };
static inline bool yen_context_type(const Header *h) {
    return (h->type == 4 || h->type == 5) && h->width == 4 && h->step == 4 && !h->big;
}
int yen_game_context(const char *, uint64_t, State *, Context);
int yen_game(const char *, uint64_t, Query *, const State *, State *, void *);
int yen_restart_game(const char *, const Identity *, Query *, State *, void *);
enum { OBSERVE_MIN_MS = 10, OBSERVE_MAX_MS = 60000, OBSERVE_MAX_SAMPLES = 601 };
typedef struct {
    size_t duration, interval, stable_for, samples, gaps;
    bool waiting;
    uint64_t elapsed;
    const char *outcome;
    char observed[YEN_TEXT];
} Observation;
int yen_game_observe(const char *, uint64_t, const State *, const Query *, const byte *,
                     Observation *);
typedef struct {
    bool attempted;
    size_t reported;
} EditReceipt;
int yen_game_edit(const char *, uint64_t, const State *, const Pattern *, const Pattern *, bool,
                  bool, EditReceipt *);
enum { PROPAGATION_MAX = 16 };
typedef struct {
    Observation window;
    size_t target;
    int error;
    bool seen[PROPAGATION_MAX], last[PROPAGATION_MAX];
    uint64_t first_ms[PROPAGATION_MAX];
} Propagation;
int yen_game_propagate(const char *, uint64_t, const State *, const State *, const Pattern *,
                       const Pattern *, bool, bool, EditReceipt *, Propagation *);
int yen_load(const char *, Source *, size_t);
int yen_save(const char *, Source *);
int yen_live(Source *, const Identity *);
enum { CHECKPOINT_SLOTS = FRAME_LIMIT, CHECKPOINT_BYTES = 8388608, CHECKPOINT_COUNT = 65536 };
typedef struct {
    uint64_t format, slot;
    char session[48 + 1], event[48 + 1], reserved[6];
} Checkpoint;
int yen_checkpoint(const char *, State *, Checkpoint *);
int yen_load_checkpoint(const char *, State *, Checkpoint *);
uint64_t yen_state_checksum(const State *);
int yen_store(const char *, State *, bool);
/* Consumes and closes the stream, including on failure. */
int yen_decode_session(FILE *, State *, Checkpoint *);
int yen_fetch(const char *, State *);
typedef void (*SessionVisitor)(void *, const char *);
int yen_list(const char *, bool);
int yen_visit_sessions(const char *, SessionVisitor, void *);
int yen_delete(const char *, bool checkpoint);
bool yen_name(const char *);
uint64_t yen_hash(const byte *, size_t);
void yen_doctor(const char *, bool omit_path);
#endif
