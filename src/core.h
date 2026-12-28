#ifndef YEN_CORE_H
#define YEN_CORE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
enum { YEN_PATTERN = 256, YEN_TEXT = 3 * YEN_PATTERN + 1, YEN_MAX = 1073741824 };
typedef unsigned char byte;
enum kind { SIGNED, UNSIGNED, YEN_FLOAT, YEN_BOOLEAN, RAW };
typedef struct {
    const char *name;
    enum kind kind;
    size_t size;
} Type;
extern const Type yen_types[12];
enum op { ANY, EQ, NE, GT, GE, LT, LE, BETWEEN, CHANGED, SAME, UP, DOWN, PLUS, MINUS, OP_COUNT };
extern const char *const yen_ops[OP_COUNT];
typedef struct {
    byte data[YEN_PATTERN], mask[YEN_PATTERN];
    size_t size;
} Pattern;
typedef struct {
    const Type *type;
    size_t width, start, end, step;
    bool big, aob;
    const byte *previous;
    bool (*cancel)(void *);
    enum op op;
    double tolerance;
    Pattern low, high;
} Query;
typedef struct {
    const byte *data;
    size_t size;
} Buffer;
typedef struct {
    byte *bits, *values;
    size_t count;
} Candidates;
typedef struct {
    uint64_t address, allocation;
} Location;
enum { CONTEXT_RADIUS = 64, CONTEXT_MAX = 4096 };
typedef struct {
    int32_t relative;
    uint32_t expected;
} Context;
bool yen_valid_delta(int32_t);
bool yen_relative(Location, int32_t, uint64_t *);
typedef bool (*Visitor)(void *, size_t, const byte *);
bool yen_number(const char *, uint64_t *);
bool yen_pattern(const char *, bool, Pattern *);
bool yen_match(const Pattern *, const byte *, size_t);
bool yen_parse(const Type *, bool, const char *, Pattern *);
bool yen_format(const Query *, const byte *, char[YEN_TEXT]);
bool yen_compare(const Query *, const byte *, const byte *);
bool yen_scan(const Query *, Buffer, const Candidates *, Candidates *, Visitor, void *);
bool yen_diff(const Query *, bool, const Candidates *, const Candidates *, Visitor, void *);
bool yen_selected(const Candidates *, size_t);
enum { FRAME_LIMIT = 8 };
enum action { REPORT_START, EARN, SPEND, IDLE, UNKNOWN };
enum behavior { STABLE, INCREASING, DECREASING, INVERSE, SYNCHRONIZED, MIXED, BEHAVIOR_COUNT };
typedef struct {
    enum action action;
    uint32_t amount;
    size_t up, down, support, inverse, contradictions;
} Event;
typedef struct {
    size_t counts[BEHAVIOR_COUNT];
    Event events[FRAME_LIMIT];
} Behavior;
bool yen_group(const Candidates *const *, size_t, bool, Behavior *);
typedef struct {
    int32_t value[FRAME_LIMIT];
} Series;
enum verdict { UNRESOLVED, CONSISTENT, CONTRADICTED, OUT_OF_RANGE };
typedef struct {
    enum verdict verdict;
    size_t frame;
} Check;
bool yen_balances(const char *, size_t, Series *);
bool yen_series(const Candidates *const *, size_t, bool, size_t, Series *);
Check yen_relation(const Event *, size_t, const Series *, const Series *, const Series *);
Check yen_expected(const Event *, size_t, const Series *, const Series *, bool, Series *);
enum { EXPLANATION_LIMIT = 8, DISCOVERY_MAX = 65536 };
typedef struct {
    size_t earned_id, spent_id;
    int32_t earned, spent, validation;
} Explanation;
enum search_stop { SEARCH_DONE, NEED_EVENTS, CANDIDATE_CAP, PAIR_CAP, DEADLINE };
typedef struct {
    size_t examined, pairs, rejected, survivors;
    enum search_stop stop;
    Explanation examples[EXPLANATION_LIMIT];
} Discovery;
bool yen_discover(const Candidates *const *, size_t, bool, const Event *, const Series *, size_t,
                  size_t, bool (*)(void *), void *, Discovery *);
#endif
