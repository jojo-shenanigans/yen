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
#endif
