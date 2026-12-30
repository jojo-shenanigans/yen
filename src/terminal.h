// Private interactive input for the CLI. Redirected streams use the line protocol in main.c.
#ifndef _WIN32
#include <termios.h>
#include <unistd.h>
#endif

enum { HISTORY_SIZE = 32, MAX_SUGGESTIONS = 24 };
typedef struct {
    char *entries[HISTORY_SIZE];
    size_t count;
#ifdef _WIN32
    DWORD input_mode, output_mode;
#else
    struct termios original;
#endif
} Terminal;

static bool terminal_start(Terminal *term) {
    if (equal(getenv("TERM"), "dumb"))
        return false;
#ifdef _WIN32
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE), output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!GetConsoleMode(input, &term->input_mode) || !GetConsoleMode(output, &term->output_mode) ||
        !SetConsoleMode(output, term->output_mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING))
        return false;
    if (!SetConsoleMode(input, ENABLE_VIRTUAL_TERMINAL_INPUT)) {
        SetConsoleMode(output, term->output_mode);
        return false;
    }
#else
    if (!isatty(STDOUT_FILENO) || tcgetattr(STDIN_FILENO, &term->original))
        return false;
    struct termios mode = term->original;
    mode.c_lflag &= (tcflag_t) ~(ICANON | ECHO | ISIG | IEXTEN);
    mode.c_iflag &= (tcflag_t) ~(IXON | ICRNL);
    mode.c_cc[VMIN] = 1;
    mode.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &mode))
        return false;
#endif
    return true;
}

static int terminal_stop(Terminal *term) {
    for (size_t i = 0; i < term->count; i++)
        free(term->entries[i]);
#ifdef _WIN32
    BOOL restored = SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), term->input_mode);
    return SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), term->output_mode) && restored ? OK : IO;
#else
    return tcsetattr(STDIN_FILENO, TCSANOW, &term->original) ? IO : OK;
#endif
}

static void prompt(const Console *console) {
    printf("yen[%s", console->name);
    if (console->game[0])
        printf(" | %s | PID %s", console->game, console->pid);
    if (console->name[0])
        printf(" | %s%" PRIu64 " candidate%s%s",
               tint(console, console->active.count ? "\033[36m" : "\033[33m"),
               console->active.count, console->active.count == 1 ? "" : "s",
               tint(console, "\033[0m"));
    if (console->active.count == 1)
        printf(" | 0x%" PRIx64 " = %s%s%s", (uint64_t)console->single.offset,
               tint(console, "\033[32m"), console->single.text, tint(console, "\033[0m"));
    printf("]> ");
}

typedef struct {
    const char *prefix;
    char common[64];
    size_t count;
} Completion;

static void suggest_word(void *ctx, const char *word) {
    Completion *c = ctx;
    if (strncmp(word, c->prefix, strlen(c->prefix)))
        return;
    if (!c->count) {
        snprintf(c->common, sizeof c->common, "%s", word);
    } else {
        if (c->count == 1)
            printf("\n%s", c->common);
        if (c->count < MAX_SUGGESTIONS)
            printf("  %s", word);
        else if (c->count == MAX_SUGGESTIONS)
            printf("  ...");
        size_t i = 0;
        while (c->common[i] && c->common[i] == word[i])
            i++;
        c->common[i] = 0;
    }
    c->count++;
}

static void suggest_words(Completion *c, const char *words, const char *prefix) {
    while (*words) {
        words += strspn(words, " ");
        size_t n = strcspn(words, " ");
        if (!n)
            break;
        char word[64];
        snprintf(word, sizeof word, "%s%.*s", prefix, (int)n, words);
        suggest_word(c, word);
        words += n;
    }
}

static void complete_line(char *line) {
    char *last = strrchr(line, ' ');
    char *start = last ? last + 1 : line;
    Completion c = {.prefix = start};
    size_t length = (size_t)(start - line);
    if (!last) {
        suggest_words(&c,
                      "first-scan next-scan scan refine matches status sessions session use undo "
                      "restart clear help exit" RELATIVE_FILTERS,
                      "");
    } else if ((length == 4 && !strncmp(line, "use ", 4)) ||
               (length >= 10 && !strncmp(start - 10, "--session ", 10))) {
        if (yen_visit_sessions(".", suggest_word, &c))
            return;
    } else if (length >= 7 && !strncmp(start - 7, "--type ", 7)) {
        for (size_t i = 0; i < sizeof yen_types / sizeof *yen_types; i++)
            suggest_word(&c, yen_types[i].name);
        suggest_words(&c, "4bytes float double", "");
    } else if (length >= 5 && !strncmp(start - 5, "--op ", 5)) {
        for (int i = 0; i < OP_COUNT; i++)
            suggest_word(&c, yen_ops[i]);
    } else if (length == 8 && !strncmp(line, "session ", 8)) {
        suggest_word(&c, "show");
    } else {
        char command[64];
        size_t n = strcspn(line, " ");
        if (n >= sizeof command)
            return;
        memcpy(command, line, n);
        command[n] = 0;
        const char *name = command;
        if (equal(name, "first-scan"))
            name = "scan";
        else if (equal(name, "next-scan") || includes(RELATIVE_FILTERS, name) ||
                 (*name && strchr("0123456789+-.", *name)))
            name = "refine";
        else if (equal(name, "session"))
            name = "show";
        if (includes(" scan refine matches show ", name)) {
            for (size_t i = 0; i < sizeof commands / sizeof *commands; i++)
                if (equal(name, commands[i].name))
                    suggest_words(&c, commands[i].options, "--");
        } else if (equal(name, "restart"))
            suggest_word(&c, "--input");
    }
    if (c.count > 1)
        putchar('\n');
    if (c.count && length + strlen(c.common) + 1 <= MAX_LINE)
        snprintf(start, MAX_LINE + 1 - length, "%s%s", c.common, c.count == 1 ? " " : "");
}

static void remember(Terminal *term, const char *line) {
    if (!*line || (term->count && equal(term->entries[term->count - 1], line)))
        return;
    char *copy = malloc(strlen(line) + 1);
    if (!copy)
        return;
    strcpy(copy, line);
    if (term->count == HISTORY_SIZE) {
        free(term->entries[0]);
        term->count--;
        memmove(term->entries, term->entries + 1, term->count * sizeof *term->entries);
    }
    term->entries[term->count++] = copy;
}

static int terminal_loop(Console *console, Terminal *term) {
    char line[MAX_LINE + 1] = {0}, draft[MAX_LINE + 1] = {0};
    size_t length = 0, index = term->count;
    bool overflow = false;
    prompt(console);
    for (;;) {
        if (fflush(stdout))
            return INCOMPLETE;
        int key = getchar();
        if (key == EOF || key == 4) {
            putchar('\n');
            return ferror(stdin) ? IO : OK;
        }
        if (key == '\r' || key == '\n' || key == 3) {
            putchar('\n');
            if (overflow)
                fputs("Invalid or oversized line.\n", stderr);
            else if (key != 3) {
                remember(term, line);
                if (!console_line(console, line))
                    return OK;
            }
            index = term->count;
            line[0] = 0;
            length = 0;
            overflow = false;
            prompt(console);
            continue;
        }
        if (key == 0)
            overflow = true;
        if (overflow)
            continue;
        if (key == 27) {
            int intro = getchar();
            if (intro != '[' && intro != 'O')
                continue;
            int arrow = getchar();
            if (arrow == 'A' && index) {
                if (index == term->count)
                    strcpy(draft, line);
                strcpy(line, term->entries[--index]);
            } else if (arrow == 'B' && index < term->count) {
                index++;
                strcpy(line, index == term->count ? draft : term->entries[index]);
            } else {
                while (arrow >= 32 && arrow < 64)
                    arrow = getchar();
                continue;
            }
        } else if (key == '\t') {
            complete_line(line);
        } else if (key == 8 || key == 127) {
            if (!length)
                continue;
            do {
                length--;
            } while (length && ((unsigned char)line[length] & 0xc0) == 0x80);
            line[length] = 0;
        } else if (key >= 32) {
            if (length == MAX_LINE) {
                overflow = true;
                continue;
            }
            line[length++] = (char)key;
            line[length] = 0;
            putchar(key);
            continue;
        } else
            continue;
        length = strlen(line);
        fputs("\r\033[2K", stdout);
        prompt(console);
        fputs(line, stdout);
    }
}
