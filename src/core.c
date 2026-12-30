#include "core.h"
#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
_Static_assert(sizeof(float) == 4 && sizeof(double) == 8 && FLT_RADIX == 2 && FLT_MANT_DIG == 24 &&
                   DBL_MANT_DIG == 53,
               "IEEE floats required");
const Type yen_types[12] = {{"i8", SIGNED, 1},     {"u8", UNSIGNED, 1},      {"i16", SIGNED, 2},
                            {"u16", UNSIGNED, 2},  {"i32", SIGNED, 4},       {"u32", UNSIGNED, 4},
                            {"i64", SIGNED, 8},    {"u64", UNSIGNED, 8},     {"f32", YEN_FLOAT, 4},
                            {"f64", YEN_FLOAT, 8}, {"bool", YEN_BOOLEAN, 1}, {"bytes", RAW, 0}};
const char *const yen_ops[OP_COUNT] = {
    "unknown", "eq",      "ne",        "gt",        "ge",        "lt",           "le",
    "between", "changed", "unchanged", "increased", "decreased", "increased-by", "decreased-by"};
bool yen_number(const char *s, uint64_t *n) {
    if (!s || !isdigit((unsigned char)*s))
        return false;
    char *end;
    errno = 0;
    *n = strtoull(s, &end, s[0] == '0' && (s[1] == 'x' || s[1] == 'X') ? 16 : 10);
    return !errno && !*end;
}
bool yen_pattern(const char *s, bool wild, Pattern *p) {
    p->size = 0;
    bool exact = false;
    while (*s) {
        if (p->size == YEN_PATTERN)
            return false;
        unsigned value = 0, mask = 0;
        for (int i = 0; i < 2; i++) {
            int c = toupper((unsigned char)*s++);
            value <<= 4;
            mask <<= 4;
            if (wild && c == '?')
                continue;
            if (!isxdigit(c))
                return false;
            value |= (unsigned)(c <= '9' ? c - '0' : c - 'A' + 10);
            mask |= 15;
            exact = true;
        }
        p->data[p->size] = (byte)value;
        p->mask[p->size++] = (byte)mask;
        if (*s && (*s++ != ' ' || !*s))
            return false;
    }
    return exact;
}
bool yen_match(const Pattern *p, const byte *b, size_t n) {
    if (p->size > n || !p->size)
        return false;
    for (size_t i = 0; i < p->size; i++)
        if ((b[i] & p->mask[i]) != p->data[i])
            return false;
    return true;
}
static uint64_t decode(const Query *q, const byte *b) {
    uint64_t v = 0;
    for (size_t i = 0; i < q->width; i++)
        v = (v << 8) | b[q->big ? i : q->width - i - 1];
    return v;
}
static double real_value(const Query *q, const byte *b) {
    uint64_t v = decode(q, b);
    if (q->width == 4) {
        uint32_t bits = (uint32_t)v;
        float f;
        memcpy(&f, &bits, 4);
        return f;
    }
    double d;
    memcpy(&d, &v, 8);
    return d;
}
bool yen_parse(const Type *t, bool big, const char *s, Pattern *p) {
    if (!s || !*s || isspace((unsigned char)*s))
        return false;
    if (t->kind == RAW)
        return yen_pattern(s, false, p);
    uint64_t v = 0;
    if (t->kind == YEN_FLOAT) {
        char *end;
        errno = 0;
        if (t->size == 4) {
            float f = strtof(s, &end);
            if (!isfinite(f) || (errno && f == 0))
                return false;
            uint32_t bits;
            memcpy(&bits, &f, 4);
            v = bits;
        } else {
            double d = strtod(s, &end);
            if (!(fabs(d) <= DBL_MAX) || (errno && d == 0))
                return false;
            memcpy(&v, &d, 8);
        }
        if (*end)
            return false;
    } else if (t->kind == YEN_BOOLEAN && (!strcmp(s, "true") || !strcmp(s, "false")))
        v = (uint64_t)(*s == 't');
    else {
        bool negative = *s == '-' && t->kind == SIGNED;
        if (!yen_number(s + negative, &v))
            return false;
        uint64_t max = UINT64_MAX >> (64 - 8 * t->size);
        if (t->kind == SIGNED)
            max = (max >> 1) + (uint64_t)negative;
        if (t->kind == YEN_BOOLEAN)
            max = 1;
        if (v > max)
            return false;
        if (negative)
            v = 0 - v;
    }
    p->size = t->size;
    for (size_t i = 0; i < t->size; i++) {
        p->data[big ? t->size - 1 - i : i] = (byte)v;
        v >>= 8;
    }
    return true;
}
bool yen_format(const Query *q, const byte *b, char out[YEN_TEXT]) {
    enum kind k = q->type->kind;
    if (k == RAW) {
        for (size_t i = 0; i < q->width; i++)
            snprintf(out + i * 3, 4, "%02X%s", (unsigned)b[i], i + 1 == q->width ? "" : " ");
        return true;
    }
    if (k == YEN_FLOAT) {
        double d = real_value(q, b);
        if (!(fabs(d) <= DBL_MAX))
            return false;
        snprintf(out, YEN_TEXT, "%.*g", q->width == 4 ? 9 : 17, d);
        return true;
    }
    uint64_t v = decode(q, b);
    if (k == YEN_BOOLEAN && v > 1)
        return false;
    if (k == SIGNED && (v >> (q->width * 8 - 1)))
        snprintf(out, YEN_TEXT, "-%" PRIu64, ((~v) & (UINT64_MAX >> (64 - q->width * 8))) + 1);
    else
        snprintf(out, YEN_TEXT, "%" PRIu64, v);
    return true;
}
static uint64_t rank_value(const Query *q, const byte *p) {
    uint64_t v = decode(q, p);
    return q->type->kind == SIGNED ? v ^ (UINT64_C(1) << (8 * q->width - 1)) : v;
}
static int order(const Query *q, const byte *a, const byte *b) {
    if (q->type->kind == RAW)
        return memcmp(a, b, q->width);
    if (q->type->kind == YEN_FLOAT) {
        double x = real_value(q, a), y = real_value(q, b);
        return fabs(x - y) <= q->tolerance ? 0 : x > y ? 1 : -1;
    }
    uint64_t x = rank_value(q, a), y = rank_value(q, b);
    return (x > y) - (x < y);
}
static bool valid_value(const Query *q, const byte *p) {
    return (q->type->kind != YEN_FLOAT || fabs(real_value(q, p)) <= DBL_MAX) &&
           (q->type->kind != YEN_BOOLEAN || *p <= 1);
}
bool yen_compare(const Query *q, const byte *p, const byte *old) {
    if (!valid_value(q, p) || (q->op >= CHANGED && (!old || !valid_value(q, old))))
        return false;
    if (q->op == ANY)
        return true;
    int c = order(q, p, q->op >= CHANGED ? old : q->low.data);
    switch (q->op) {
    case SAME:
    case EQ:
        return !c;
    case CHANGED:
    case NE:
        return c != 0;
    case UP:
    case GT:
        return c > 0;
    case DOWN:
    case LT:
        return c < 0;
    case GE:
        return c >= 0;
    case LE:
        return c <= 0;
    case BETWEEN:
        return c >= 0 && order(q, p, q->high.data) <= 0;
    case PLUS:
    case MINUS: {
        const byte *a = q->op == PLUS ? p : old, *b = q->op == PLUS ? old : p;
        if (q->type->kind == YEN_FLOAT)
            return fabs((real_value(q, a) - real_value(q, b)) - real_value(q, q->low.data)) <=
                   q->tolerance;
        uint64_t x = rank_value(q, a), y = rank_value(q, b);
        return x >= y && x - y == decode(q, q->low.data);
    }
    default:
        return false;
    }
}
bool yen_selected(const Candidates *c, size_t i) { return (c->bits[i / 8] & (1u << (i % 8))) != 0; }
bool yen_scan(const Query *q, Buffer buf, const Candidates *old, Candidates *out, Visitor visit,
              void *ctx) {
    if (!q->width || !q->step || q->start > q->end || q->end > buf.size ||
        (!old && !q->previous && q->op >= CHANGED))
        return false;
    size_t prior = 0;
    size_t iterations = 0;
    // Integer literals already have the requested byte order. Equality needs no decoding.
    bool exact_integer =
        !old && !q->aob && q->op == EQ && (q->type->kind == SIGNED || q->type->kind == UNSIGNED);
    out->count = 0;
    for (size_t i = q->start; i <= q->end && q->width <= q->end - i;) {
        const byte *p = buf.data + i;
        if (q->cancel && !(iterations++ % 4096) && q->cancel(ctx))
            return false;
        if (!old || yen_selected(old, i)) {
            const byte *before = old           ? old->values + prior++ * q->width
                                 : q->previous ? q->previous + i
                                               : NULL;
            bool match;
            if (exact_integer)
                match = *p == q->low.data[0] && !memcmp(p, q->low.data, q->width);
            else
                match = q->aob ? yen_match(&q->low, p, buf.size - i) : yen_compare(q, p, before);
            if (match) {
                if (out->bits)
                    out->bits[i / 8] |= (byte)(1u << (i % 8));
                if (out->values)
                    memcpy(out->values + out->count * q->width, p, q->width);
                out->count++;
                if (visit && !visit(ctx, i, p))
                    return false;
            }
        }
        if (q->step > q->end - i)
            break;
        i += q->step;
    }
    return true;
}

// Refinement can only remove locations. Reject additions or changed allocation identities.
bool yen_diff(const Query *q, bool game, const Candidates *before, const Candidates *after,
              Visitor visit, void *ctx) {
    if (!q->width || !q->step || after->count > before->count ||
        (game && (q->start || q->end != before->count)))
        return false;
    const Location *a = (const Location *)before->bits, *b = (const Location *)after->bits;
    size_t j = 0, k = 0;
    for (size_t i = q->start; i < q->end; i += game ? 1 : q->step) {
        size_t offset = i;
        if (game) {
            if (j == after->count)
                break;
            if (a[k].address != b[j].address) {
                k++;
                continue;
            }
            if (a[k].allocation != b[j].allocation)
                return false;
            offset = a[k].address;
        } else {
            if (!yen_selected(before, i)) {
                if (yen_selected(after, i))
                    return false;
                continue;
            }
            if (!yen_selected(after, i)) {
                k++;
                continue;
            }
        }
        if (j >= after->count || k >= before->count)
            return false;
        const byte *value = after->values + j * q->width;
        if (!valid_value(q, value) || !valid_value(q, before->values + k * q->width))
            return false;
        if (visit && yen_compare(q, value, before->values + k * q->width) &&
            !visit(ctx, offset, value))
            return false;
        j++;
        k++;
    }
    return j == after->count;
}

// Align survivors by location. A disappeared allocation never contributes a zero delta.
bool yen_group(const Candidates *const *frames, size_t n, bool game, Behavior *result) {
    if (n < 2 || n > FRAME_LIMIT)
        return false;
    size_t cursor[FRAME_LIMIT] = {0};
    const Candidates *last = frames[n - 1];
    for (size_t i = 0; i < last->count; i++) {
        bool up = false, down = false, sync = true, inverse = true;
        int32_t previous = 0;
        for (size_t j = 0; j < n; j++) {
            const Candidates *s = frames[j];
            size_t k = i;
            if (game) {
                const Location *loc = (const Location *)s->bits;
                Location target = ((const Location *)last->bits)[i];
                k = cursor[j];
                while (k < s->count && loc[k].address < target.address)
                    k++;
                if (k == s->count || loc[k].address != target.address ||
                    loc[k].allocation != target.allocation)
                    return false;
                cursor[j] = k + 1;
            }
            if (k >= s->count)
                return false;
            int32_t current;
            memcpy(&current, s->values + 4 * k, 4);
            int64_t delta = (int64_t)current - previous;
            previous = current;
            if (!j)
                continue;
            Event *e = &result->events[j];
            if (delta > 0) {
                e->up++;
                up = true;
            }
            if (delta < 0) {
                e->down++;
                down = true;
            }
            if (e->action == UNKNOWN) {
                if (delta)
                    sync = inverse = false;
                continue;
            }
            if (e->action == IDLE) {
                if (delta) {
                    e->contradictions++;
                    sync = inverse = false;
                } else
                    e->support++;
                continue;
            }
            bool size_ok = delta && (!e->amount || llabs(delta) == e->amount);
            bool aligned = size_ok && ((delta > 0) == (e->action == EARN));
            sync = sync && aligned;
            inverse = inverse && (size_ok && !aligned);
            if (aligned)
                e->support++;
            else if (size_ok)
                e->inverse++;
            else
                e->contradictions++;
        }
        enum behavior kind = !up && !down ? STABLE
                             : sync       ? SYNCHRONIZED
                             : inverse    ? INVERSE
                             : up && down ? MIXED
                             : up         ? INCREASING
                                          : DECREASING;
        result->counts[kind]++;
    }
    return true;
}

bool yen_balances(const char *text, size_t n, Series *out) {
    if (!text || !n || n > FRAME_LIMIT)
        return false;
    for (size_t i = 0; i < n; i++) {
        bool negative = *text == '-';
        const char *digits = text + negative;
        size_t len = strspn(digits, "0123456789");
        if (!len || len > 10 || (len > 1 && digits[0] == '0'))
            return false;
        int64_t value = 0;
        for (size_t j = 0; j < len; j++)
            value = value * 10 + (digits[j] - '0');
        if (negative)
            value = -value;
        if (value < INT32_MIN || value > INT32_MAX)
            return false;
        out->value[i] = (int32_t)value;
        text = digits + len;
        if (i + 1 < n && *text++ != ',')
            return false;
    }
    return !*text;
}

// IDs are one-based baseline ordinals, never live addresses.
bool yen_series(const Candidates *const *frames, size_t n, bool game, size_t id, Series *series) {
    if (!n || n > FRAME_LIMIT || !id || id > frames[0]->count)
        return false;
    for (size_t i = 0; i < n; i++) {
        const Candidates *s = frames[i];
        size_t k = id - 1;
        if (game && i) {
            const Location *locations = (const Location *)s->bits;
            Location target = ((const Location *)frames[0]->bits)[k];
            size_t end = s->count;
            k = 0;
            while (k < end) {
                size_t mid = k + (end - k) / 2;
                if (locations[mid].address < target.address)
                    k = mid + 1;
                else
                    end = mid;
            }
            if (k == s->count || locations[k].address != target.address ||
                locations[k].allocation != target.allocation)
                return false;
        }
        if (k >= s->count)
            return false;
        memcpy(&series->value[i], s->values + 4 * k, 4);
    }
    return true;
}

static bool role_step(const Series *s, size_t i, const Event *e, enum action role) {
    int64_t delta = (int64_t)s->value[i] - s->value[i - 1];
    return e->action == role ? delta > 0 && (!e->amount || delta == e->amount) : delta == 0;
}

Check yen_relation(const Event *events, size_t n, const Series *balance, const Series *earned,
                   const Series *spent) {
    if (n < 4 || n > FRAME_LIMIT)
        return (Check){UNRESOLVED, 0};
    bool gain = false, purchase = false;
    for (size_t i = 0; i < n; i++) {
        const Event *e = &events[i];
        if (i && e->action != EARN && e->action != SPEND && e->action != IDLE)
            return (Check){UNRESOLVED, i + 1};
        // The final event may falsify the fit but cannot supply missing training evidence.
        if (i == n - 1 && (!gain || !purchase || e->action == IDLE))
            return (Check){UNRESOLVED, 0};
        int64_t delta = (int64_t)earned->value[i] - spent->value[i];
        if (delta < INT32_MIN || delta > INT32_MAX)
            return (Check){OUT_OF_RANGE, i + 1};
        if (delta != balance->value[i] ||
            (i && (!role_step(earned, i, e, EARN) || !role_step(spent, i, e, SPEND))))
            return (Check){CONTRADICTED, i + 1};
        if (i) {
            gain |= e->action == EARN;
            purchase |= e->action == SPEND;
        }
    }
    return (Check){CONSISTENT, 0};
}

Check yen_expected(const Event *events, size_t n, const Series *balance, const Series *known,
                   bool missing_earned, Series *expected) {
    if (!n || n > FRAME_LIMIT)
        return (Check){UNRESOLVED, 0};
    for (size_t i = 0; i < n; i++) {
        int64_t value = (int64_t)known->value[i] +
                        (missing_earned ? (int64_t)balance->value[i] : -(int64_t)balance->value[i]);
        if (value < INT32_MIN || value > INT32_MAX)
            return (Check){OUT_OF_RANGE, i + 1};
        expected->value[i] = (int32_t)value;
    }
    return yen_relation(events, n, balance, missing_earned ? expected : known,
                        missing_earned ? known : expected);
}

typedef struct {
    size_t id;
    Series samples;
} Operand;

// Test eligibility only on the training prefix. The last sample can only reject a fit.
static bool eligible_role(const Event *events, size_t n, const Series *s, enum action role) {
    for (size_t i = 1; i < n - 1; i++)
        if (!role_step(s, i, &events[i], role))
            return false;
    return true;
}
bool yen_discover(const Candidates *const *frames, size_t n, bool game, const Event *events,
                  const Series *balance, size_t candidates, size_t pairs, bool (*cancel)(void *),
                  void *ctx, Discovery *out) {
    if (n > FRAME_LIMIT || !candidates || candidates > DISCOVERY_MAX || !pairs ||
        pairs > DISCOVERY_MAX)
        return false;
    *out = (Discovery){.stop = NEED_EVENTS};
    if (n < 4 || (events[n - 1].action != EARN && events[n - 1].action != SPEND))
        return true;
    bool gain = false, purchase = false;
    for (size_t i = 1; i < n - 1; i++) {
        if (events[i].action == EARN)
            gain = true;
        else if (events[i].action == SPEND)
            purchase = true;
        else if (events[i].action != IDLE)
            return true;
    }
    if (!gain || !purchase)
        return true;
    size_t count = frames[0]->count < candidates ? frames[0]->count : candidates;
    out->stop = count < frames[0]->count ? CANDIDATE_CAP : SEARCH_DONE;
    if (!count)
        return true;
    Operand *pool = calloc(count, sizeof *pool);
    if (!pool)
        return false;
    // Independent gains and purchases make the two roles disjoint.
    size_t earned = 0, spent = count;
    for (size_t i = 0; i < count; i++) {
        if (i % 128 == 0 && cancel && cancel(ctx)) {
            out->stop = DEADLINE;
            goto done;
        }
        Operand op = {.id = i + 1};
        out->examined++;
        if (!yen_series(frames, n, game, op.id, &op.samples))
            continue;
        if (eligible_role(events, n, &op.samples, EARN))
            pool[earned++] = op;
        else if (eligible_role(events, n, &op.samples, SPEND))
            pool[--spent] = op;
    }
    for (size_t i = 0; i < earned && spent < count; i++) {
        for (size_t j = count; j > spent; j--) {
            if (out->pairs == pairs) {
                out->stop = PAIR_CAP;
                goto done;
            }
            if (out->pairs % 128 == 0 && cancel && cancel(ctx)) {
                out->stop = DEADLINE;
                goto done;
            }
            const Operand *a = &pool[i], *b = &pool[j - 1];
            out->pairs++;
            Check fit = yen_relation(events, n, balance, &a->samples, &b->samples);
            if (fit.verdict != CONSISTENT) {
                if (fit.frame == n)
                    out->rejected++;
                continue;
            }
            if (out->survivors < EXPLANATION_LIMIT)
                out->examples[out->survivors] =
                    (Explanation){a->id, b->id, a->samples.value[n - 1], b->samples.value[n - 1],
                                  balance->value[n - 1]};
            out->survivors++;
        }
    }
done:
    free(pool);
    return true;
}

bool yen_valid_delta(int32_t delta) {
    return delta && delta >= -CONTEXT_RADIUS && delta <= CONTEXT_RADIUS && delta % 4 == 0;
}
bool yen_relative(Location loc, int32_t delta, uint64_t *address) {
    if (!yen_valid_delta(delta) || !loc.allocation || loc.address < loc.allocation ||
        loc.address % 4 || loc.address > UINTPTR_MAX - 4)
        return false;
    if (delta < 0) {
        uint64_t back = (uint64_t)(-delta);
        if (back > loc.address - loc.allocation)
            return false;
        *address = loc.address - back;
    } else {
        if (loc.address > UINTPTR_MAX - 4 - (uint64_t)delta)
            return false;
        *address = loc.address + (uint64_t)delta;
    }
    return true;
}
