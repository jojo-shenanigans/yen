#include "core.h"
#undef NDEBUG
#include <assert.h>
#include <string.h>
static bool stop_now(void *ctx) { return ctx != NULL; }
static void test_sparse_discovery(void) {
    Location loc[] = {{4096, 4096}, {4100, 4096}, {4104, 4096}};
    int32_t values[][3] = {{0, 33, 0}, {0, 33, 25}, {0, 67, 25}, {0, 67, 30}};
    Candidates samples[4];
    const Candidates *frames[4];
    for (size_t i = 0; i < 4; i++) {
        size_t skip = i ? 1 : 0;
        samples[i] = (Candidates){(byte *)(loc + skip), (byte *)(values[i] + skip), 3 - skip};
        frames[i] = &samples[i];
    }
    Event events[4] = {{0}, {.action = SPEND}, {.action = EARN}, {.action = SPEND}};
    Series balances = {{33, 8, 42, 37}};
    Discovery d;
    assert(yen_discover(frames, 4, true, events, &balances, 3, 1, stop_now, &d, &d));
    assert(d.stop == DEADLINE && !d.pairs);
    assert(yen_discover(frames, 4, true, events, &balances, 3, 1, NULL, NULL, &d));
    assert(d.survivors == 1 && d.examples[0].earned_id == 2 && d.examples[0].spent_id == 3);
    assert(d.examples[0].earned == 67 && d.examples[0].spent == 30);
    assert(d.examples[0].validation == 37);
    events[1].action = UNKNOWN;
    assert(yen_discover(frames, 4, true, events, &balances, 3, 1, NULL, NULL, &d));
    assert(d.stop == NEED_EVENTS && !d.survivors);
    assert(!yen_discover(frames, 4, true, events, &balances, 3, DISCOVERY_MAX + 1, NULL, NULL, &d));
}
static void test_integer_scan(void) {
    for (size_t t = 0; t < 8; t++) {
        for (int big = 0; big <= 1; big++) {
            byte data[32] = {0}, bits[4] = {0}, values[32] = {0};
            Query q = {.type = &yen_types[t],
                       .width = yen_types[t].size,
                       .big = big != 0,
                       .op = EQ,
                       .step = 1,
                       .start = 1,
                       .end = sizeof data};
            assert(yen_parse(q.type, q.big, q.type->kind == SIGNED ? "-2" : "129", &q.low));
            memcpy(data + 1, q.low.data, q.width);
            memcpy(data + 11, q.low.data, q.width);
            data[11 + q.width - 1] ^= 1;
            memcpy(data + sizeof data - q.width, q.low.data, q.width);
            Candidates out = {bits, values, 0};
            assert(yen_scan(&q, (Buffer){data, sizeof data}, NULL, &out, NULL, NULL));
            assert(out.count == 2 && !memcmp(values, q.low.data, q.width) &&
                   !memcmp(values + q.width, q.low.data, q.width));
            for (size_t i = 1; i <= sizeof data - q.width; i++)
                assert(yen_selected(&out, i) == yen_compare(&q, data + i, NULL));
        }
    }
}

int main(void) {
    test_integer_scan();
    test_sparse_discovery();
    uint64_t neighbor;
    assert(!yen_relative((Location){UINT64_MAX - 7, 4096}, 4, &neighbor));
    assert(!yen_relative((Location){4096, 4096}, -4, &neighbor));
    assert(!yen_relative((Location){4096, 4096}, INT32_MIN, &neighbor));
    assert(!yen_relative((Location){4096, 4096}, 0, &neighbor));
    assert(yen_relative((Location){4160, 4096}, -64, &neighbor) && neighbor == 4096);
    assert(yen_relative((Location){4096, 4096}, 64, &neighbor) && neighbor == 4160);
    Pattern p;
    assert(yen_pattern("?? a? ?B", true, &p) && yen_match(&p, (const byte *)"x\xab\x0b", 3));
    assert(!yen_match(&p, (const byte *)"", 0));
    const char *bad[] = {"", "??", "?", "0", "A A", "AA  BB", "AA ", "0Z"};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
        assert(!yen_pattern(bad[i], true, &p));
    for (int i = 0; i < 12; i++)
        for (int j = 0; j < 2; j++) {
            Query q = {.type = yen_types + i, .big = j != 0};
            const char *s = i == 11 ? "00 FF" : "1";
            assert(yen_parse(q.type, q.big, s, &q.low));
            q.width = q.low.size;
            char out[YEN_TEXT];
            assert(yen_format(&q, q.low.data, out) && !strcmp(out, s));
        }
    Query q = {.type = &yen_types[7], .width = 8, .op = UP};
    assert(yen_parse(q.type, false, "18446744073709551614", &q.low));
    assert(yen_parse(q.type, false, "18446744073709551615", &q.high));
    assert(yen_compare(&q, q.high.data, q.low.data));
    q.op = EQ;
    assert(!yen_compare(&q, q.high.data, NULL));
    q.type = &yen_types[9];
    assert(yen_parse(q.type, false, "1", &q.low));
    assert(yen_parse(q.type, false, "1.0000000000000002", &q.high));
    assert(!yen_compare(&q, q.high.data, NULL));
    Location left = {4096, 4096}, right = {4096, 2048};
    Candidates first = {(byte *)&left, q.low.data, 1}, second = {(byte *)&right, q.low.data, 1};
    q.op = CHANGED;
    q.end = q.step = 1;
    assert(!yen_diff(&q, true, &first, &second, NULL, NULL));
    right = left;
    assert(yen_diff(&q, true, &first, &second, NULL, NULL));
    int32_t low = INT32_MIN, high = INT32_MAX;
    first.values = (byte *)&low;
    second.values = (byte *)&high;
    const Candidates *frames[] = {&first, &second};
    Behavior result = {0};
    result.events[1].action = EARN;
    result.events[1].amount = UINT32_MAX;
    assert(!yen_group(frames, FRAME_LIMIT + 1, true, &result));
    right.allocation = 2048;
    assert(!yen_group(frames, 2, true, &result));
    right = left;
    assert(yen_group(frames, 2, true, &result));
    assert(result.counts[SYNCHRONIZED] == 1 && result.events[1].support == 1);
    return 0;
}
