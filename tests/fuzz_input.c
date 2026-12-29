// Keep parse() private to the CLI. Never dispatch commands from fuzz input.
#define YEN_FUZZ
#include "../src/main.c"

int LLVMFuzzerTestOneInput(const byte *data, size_t size);
int LLVMFuzzerTestOneInput(const byte *data, size_t size) {
    if (!size || size > 4096)
        return 0;
    char text[4097];
    memcpy(text, data, size);
    text[size] = 0;
    for (int checkpoint = 0; checkpoint < 2; checkpoint++) {
        FILE *stream = fmemopen(text, size, "rb");
        if (!stream)
            continue;
        Checkpoint cp;
        State state = {0};
        yen_decode_session(stream, &state, checkpoint ? &cp : NULL);
        free(state.set.bits);
        free(state.set.values);
    }
    char *argv[96] = {"yen"};
    int argc = 1;
    for (size_t i = 0; i < size && argc < 96; i++) {
        if (text[i] == ' ')
            text[i] = 0;
        if (text[i] && (!i || !text[i - 1]))
            argv[argc++] = text + i;
    }
    Args args = {0};
    if (parse(&args, argc, argv) == OK) {
        uint64_t n;
        (void)number(&args, "skip", 0, UINT64_MAX, &n);
        (void)number(&args, "limit", 20, PAGE_MAX, &n);
    }
    return 0;
}
