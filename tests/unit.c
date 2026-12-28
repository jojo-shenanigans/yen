#include "core.h"
#undef NDEBUG
#include <assert.h>
#include <string.h>
int main(void) {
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
