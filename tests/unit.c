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
    return 0;
}
