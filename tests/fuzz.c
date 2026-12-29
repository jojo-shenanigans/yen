#include "core.h"
#include <string.h>

int LLVMFuzzerTestOneInput(const byte *data, size_t size);
int LLVMFuzzerTestOneInput(const byte *data, size_t size) {
    if (!size || size > YEN_TEXT)
        return 0;
    char text[YEN_TEXT + 1];
    memcpy(text, data, size);
    text[size] = 0;
    Series series;
    (void)yen_balances(text, 1 + data[0] % FRAME_LIMIT, &series);
    Pattern pattern;
    if (yen_pattern(text, true, &pattern))
        (void)yen_match(&pattern, data, size);
    for (size_t i = 0; i < 12; i++) {
        Query q = {.type = yen_types + i, .big = (data[0] & 1) != 0};
        if (yen_parse(q.type, q.big, text, &q.low)) {
            q.width = q.low.size;
            char out[YEN_TEXT];
            (void)yen_format(&q, q.low.data, out);
        }
    }
    return 0;
}
