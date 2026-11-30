/* Preprocessor (#include, object-like #define, #ifdef/#ifndef/#else) and tokenizer. */
char *cursor;
char *file_name;
int line;
struct Input inputs[INPUT_MAX];
int input_depth;
int macro_depth;
int token_kind;
int token_value;
int token_unsigned;
char token_text[TOKEN_MAX];
int token_length;
char *macro_name[MACRO_MAX];
char *macro_body[MACRO_MAX];
int macro_count;
char *include_dirs[16];
int include_dir_count;
char *punctuators[24];

int string_length(char *s)
{
    int n = 0;
    while (s[n])
        n++;
    return n;
}
int string_equal(char *a, char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}
void print_text(char *s)
{
    write(2, s, string_length(s));
}
void compile_error(char *message)
{
    char digits[12];
    int i = 11;
    int n = line;
    digits[i] = 0;
    do {
        digits[--i] = '0' + n % 10;
        n /= 10;
    } while (n);
    print_text("sh4cc: ");
    if (file_name)
        print_text(file_name);
    print_text(":");
    print_text(digits + i);
    print_text(": ");
    print_text(message);
    print_text("\n");
    exit(1);
}
char *intern_string(char *text, int length)
{
    char *copy = pool + pool_used;
    int i;
    if (pool_used + local_pool + length + 1 >= POOL_MAX)
        compile_error("name pool full");
    for (i = 0; i < length; i++)
        pool[pool_used++] = text[i];
    pool[pool_used++] = 0;
    return copy;
}
/* a copy that is released with the current function */
char *intern_local(char *text, int length)
{
    char *copy;
    int i;
    if (!in_function)
        return intern_string(text, length);
    if (pool_used + local_pool + length + 1 >= POOL_MAX)
        compile_error("name pool full");
    local_pool += length + 1;
    copy = pool + POOL_MAX - local_pool;
    for (i = 0; i < length; i++)
        copy[i] = text[i];
    copy[length] = 0;
    return copy;
}
/* ----- source windows: each open file has WINDOW bytes of the arena ----- */
int file_fd[FILE_DEPTH];
int file_base[FILE_DEPTH];
int file_end[FILE_DEPTH];
int file_depth;
void push_input(char *text, int is_file)
{
    if (input_depth >= INPUT_MAX)
        compile_error("includes or macros nested too deeply");
    inputs[input_depth].resume = cursor;
    inputs[input_depth].file_name = file_name;
    inputs[input_depth].line = line;
    inputs[input_depth].is_file = is_file;
    input_depth++;
    cursor = text;
    if (!is_file)
        macro_depth++;
}
void pop_input(void)
{
    input_depth--;
    cursor = inputs[input_depth].resume;
    if (inputs[input_depth].is_file) {
        line = inputs[input_depth].line;
        file_name = inputs[input_depth].file_name;
        file_depth--;
        if (file_fd[file_depth] >= 0) {
            close(file_fd[file_depth]);
            source_used = file_base[file_depth];
        }
    } else
        macro_depth--;
}
/* keeps at least half a window of the current file ahead of the cursor */
void refill(void)
{
    int level;
    char *base;
    int kept;
    int i;
    int n;
    int end;
    if (macro_depth || !file_depth)
        return;
    level = file_depth - 1;
    if (file_fd[level] < 0 || file_end[level] < 0)
        return;
    base = source_arena + file_base[level];
    end = file_end[level];
    if (base + end - cursor >= WINDOW / 2)
        return;
    kept = base + end - cursor;
    for (i = 0; i < kept; i++)
        base[i] = cursor[i];
    cursor = base;
    while (kept < WINDOW - 1) {
        n = read(file_fd[level], base + kept, WINDOW - 1 - kept);
        if (n < 0)
            compile_error("cannot read source");
        if (!n)
            break;
        kept += n;
    }
    base[kept] = 0;
    file_end[level] = kept < WINDOW - 1 ? -1 : kept;
}
/* starts reading a file; returns 0 if it cannot be opened */
int open_source(char *path)
{
    int fd;
    int level = file_depth;
    fd = open(path, 0, 0);
    if (fd < 0)
        return 0;
    if (level >= FILE_DEPTH || source_used + WINDOW > SOURCE_MAX)
        compile_error("includes nested too deeply");
    file_fd[level] = fd;
    file_base[level] = source_used;
    file_end[level] = 0;
    source_used += WINDOW;
    source_arena[file_base[level]] = 0;
    push_input(source_arena + file_base[level], 1);
    file_depth++;
    file_name = path;
    line = 1;
    refill();
    return 1;
}
void open_builtin(char *text, char *name)
{
    if (file_depth >= FILE_DEPTH)
        compile_error("includes nested too deeply");
    file_fd[file_depth] = -1;
    push_input(text, 1);
    file_depth++;
    file_name = name;
    line = 1;
}
int is_identifier_char(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (c >= '0' && c <= '9');
}
int find_macro(char *name)
{
    int i;
    for (i = macro_count - 1; i >= 0; i--)
        if (macro_name[i][0] == name[0] && string_equal(macro_name[i], name))
            return i;
    return -1;
}
void define_macro(char *name, char *body)
{
    if (macro_count >= MACRO_MAX)
        compile_error("too many macros");
    macro_name[macro_count] = name;
    macro_body[macro_count++] = body;
}
void read_word(char *out)
{
    int n = 0;
    while (*cursor == ' ' || *cursor == '\t')
        cursor++;
    while (is_identifier_char(*cursor) && n < 255)
        out[n++] = *cursor++;
    out[n] = 0;
}
void skip_line(void)
{
    for (;;) {
        refill();
        if (!*cursor || *cursor == '\n')
            return;
        cursor++;
    }
}
/* skip a disabled region up to its #endif (or #else when stop_at_else) */
void skip_conditional(int stop_at_else)
{
    int level = 0;
    char word[256];
    for (;;) {
        refill();
        if (!*cursor)
            return;
        if (*cursor == '\n') {
            line++;
            cursor++;
            while (*cursor == ' ' || *cursor == '\t')
                cursor++;
            if (*cursor == '#') {
                cursor++;
                read_word(word);
                if (string_equal(word, "ifdef") || string_equal(word, "ifndef") ||
                    string_equal(word, "if"))
                    level++;
                else if (string_equal(word, "endif")) {
                    if (!level)
                        return;
                    level--;
                } else if (string_equal(word, "else") && !level && stop_at_else)
                    return;
            }
        } else
            cursor++;
    }
}
/* headers that need no file on disk */
char *builtin_header(char *name)
{
    if (string_equal(name, "stdint.h"))
        return "#ifndef SH4CC_STDINT\n#define SH4CC_STDINT\ntypedef signed char int8_t; typedef "
               "unsigned char uint8_t;\ntypedef short int16_t; typedef unsigned short "
               "uint16_t;\ntypedef int int32_t; typedef unsigned int uint32_t;\ntypedef int "
               "intptr_t; typedef unsigned int uintptr_t;\n#endif\n";
    if (string_equal(name, "stddef.h"))
        return "#ifndef SH4CC_STDDEF\n#define SH4CC_STDDEF\n#define NULL ((void*)0)\ntypedef "
               "unsigned int size_t;\n#endif\n";
    return 0;
}
char *join_path(char *dir, int dir_length, char *name)
{
    char path[512];
    int n = 0;
    int i;
    for (i = 0; i < dir_length && n < 500; i++)
        path[n++] = dir[i];
    if (n && path[n - 1] != '/')
        path[n++] = '/';
    for (i = 0; name[i] && n < 511; i++)
        path[n++] = name[i];
    return intern_string(path, n);
}
void handle_include(void)
{
    char name[256];
    int n = 0;
    int closing;
    int i;
    int slash = 0;
    char *path;
    char *text;
    int found = 0;
    while (*cursor == ' ' || *cursor == '\t')
        cursor++;
    closing = *cursor == '<' ? '>' : '"';
    cursor++;
    while (*cursor && *cursor != closing && n < 255)
        name[n++] = *cursor++;
    name[n] = 0;
    skip_line();
    if (closing == '"') {
        for (i = 0; file_name[i]; i++)
            if (file_name[i] == '/' || file_name[i] == '\\')
                slash = i + 1;
        path = join_path(file_name, slash, name);
        found = open_source(path);
    }
    for (i = 0; !found && i < include_dir_count; i++) {
        path = join_path(include_dirs[i], string_length(include_dirs[i]), name);
        found = open_source(path);
    }
    if (found)
        return;
    text = builtin_header(name);
    if (!text) {
        print_text(name);
        compile_error("include file not found (use -I)");
    }
    open_builtin(text, intern_string(name, n));
}
void handle_directive(void)
{
    char word[256];
    int negate;
    char *start;
    read_word(word);
    if (string_equal(word, "include")) {
        handle_include();
        return;
    }
    if (string_equal(word, "define")) {
        char *name;
        read_word(word);
        if (*cursor == '(')
            compile_error("function-like macros are not supported");
        name = intern_string(word, string_length(word));
        start = cursor;
        while (*cursor && *cursor != '\n' &&
               !(*cursor == '/' && (cursor[1] == '*' || cursor[1] == '/'))) {
            if (*cursor == '\\' && (cursor[1] == '\n' || cursor[1] == '\r'))
                compile_error("multi-line macros are not supported");
            cursor++;
        }
        define_macro(name, intern_string(start, cursor - start));
    } else if (string_equal(word, "ifdef") || string_equal(word, "ifndef")) {
        negate = word[2] == 'n';
        read_word(word);
        if ((find_macro(word) >= 0) == negate)
            skip_conditional(1);
    } else if (string_equal(word, "else"))
        skip_conditional(0);
    else if (string_equal(word, "undef")) {
        int m;
        read_word(word);
        m = find_macro(word);
        if (m >= 0)
            macro_name[m] = "";
    } else if (!string_equal(word, "endif") && !string_equal(word, "pragma"))
        compile_error("unsupported preprocessor directive");
    skip_line();
}
int digit_value(int c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return 99;
}
int read_char(void)
{
    int c = *cursor++;
    int value;
    int i;
    if (c != '\\')
        return c;
    c = *cursor++;
    if (c >= '0' && c <= '7') {
        value = c - '0';
        for (i = 0; i < 2 && *cursor >= '0' && *cursor <= '7'; i++)
            value = value * 8 + *cursor++ - '0';
        return value;
    }
    if (c == 'x') {
        value = 0;
        while (digit_value(*cursor) < 16)
            value = value * 16 + digit_value(*cursor++);
        return value;
    }
    if (c == 'n')
        return 10;
    if (c == 't')
        return 9;
    if (c == 'r')
        return 13;
    return c;
}
void next_token(void)
{
    int c;
    int i;
    int length;
    int macro;
    char *p;
    for (;;) {
        refill();
        c = *cursor;
        if (!c) {
            if (input_depth > 1) {
                pop_input();
                continue;
            }
            token_kind = KEOF;
            token_text[0] = 0;
            return;
        }
        if (c == '\n') {
            if (!macro_depth)
                line++;
            cursor++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            cursor++;
            continue;
        }
        if (c == '/' && cursor[1] == '/') {
            skip_line();
            continue;
        }
        if (c == '/' && cursor[1] == '*') {
            cursor += 2;
            for (;;) {
                refill();
                if (!*cursor || (*cursor == '*' && cursor[1] == '/'))
                    break;
                if (*cursor == '\n')
                    line++;
                cursor++;
            }
            if (*cursor)
                cursor += 2;
            continue;
        }
        if (c == '#') {
            cursor++;
            handle_directive();
            continue;
        }
        break;
    }
    token_length = 0;
    if (c >= '0' && c <= '9') {
        int radix = 10;
        token_value = 0;
        token_unsigned = 0;
        token_kind = KNUM;
        if (c == '0') {
            radix = 8;
            cursor++;
            if (*cursor == 'x' || *cursor == 'X') {
                radix = 16;
                cursor++;
            }
        }
        while (digit_value(*cursor) < radix)
            token_value = token_value * radix + digit_value(*cursor++);
        while (*cursor == 'u' || *cursor == 'U' || *cursor == 'l' || *cursor == 'L') {
            if (*cursor == 'u' || *cursor == 'U')
                token_unsigned = 1;
            cursor++;
        }
        if (token_value < 0 && radix != 10)
            token_unsigned = 1;
        token_text[0] = 0;
        return;
    }
    if (is_identifier_char(c)) {
        while (is_identifier_char(*cursor) && token_length < 255)
            token_text[token_length++] = *cursor++;
        token_text[token_length] = 0;
        macro = find_macro(token_text);
        if (macro >= 0) {
            push_input(macro_body[macro], 0);
            next_token();
            return;
        }
        token_kind = KID;
        return;
    }
    if (c == '\'') {
        cursor++;
        token_value = read_char();
        cursor++;
        token_kind = KNUM;
        token_unsigned = 0;
        token_text[0] = 0;
        return;
    }
    if (c == '"') {
        cursor++;
        while (*cursor && *cursor != '"') {
            if (token_length >= TOKEN_MAX - 1)
                compile_error("string too long");
            token_text[token_length++] = read_char();
        }
        cursor++;
        token_text[token_length] = 0;
        token_kind = KSTR;
        return;
    }
    token_kind = KPUNCT;
    for (i = 0; i < 22; i++) {
        p = punctuators[i];
        length = 0;
        while (p[length] && cursor[length] == p[length])
            length++;
        if (!p[length]) {
            for (i = 0; i < length; i++)
                token_text[i] = *cursor++;
            token_text[length] = 0;
            return;
        }
    }
    token_text[0] = *cursor++;
    token_text[1] = 0;
}
int token_is(char *s)
{
    return (token_kind == KPUNCT || token_kind == KID) && token_text[0] == s[0] &&
           string_equal(token_text, s);
}
int accept(char *s)
{
    if (token_is(s)) {
        next_token();
        return 1;
    }
    return 0;
}
void expect(char *s)
{
    if (!accept(s)) {
        print_text("expected '");
        print_text(s);
        print_text("' before '");
        print_text(token_text);
        print_text("'\n");
        compile_error("syntax error");
    }
}
/* ----- spooled sections ----- */
char spool_path_buffer[256];
char *spool_path(struct Spool *s)
{
    int n = 0;
    int i;
    while (output_path[n] && n < 250) {
        spool_path_buffer[n] = output_path[n];
        n++;
    }
    for (i = 0; s->suffix[i]; i++)
        spool_path_buffer[n++] = s->suffix[i];
    spool_path_buffer[n] = 0;
    return spool_path_buffer;
}
void spool_write(struct Spool *s, char *bytes, int n)
{
    if (s->fd < 0)
        s->fd = open(spool_path(s), OUTPUT_FLAGS, 420);
    if (s->fd < 0 || write(s->fd, bytes, n) != n)
        compile_error("cannot write a temporary file");
    s->flushed += n;
}
/* makes data[offset - flushed] valid; the window slides forward by halves */
int window_index(struct Spool *s, char *window, int capacity, int offset)
{
    int i;
    int half = capacity / 2;
    while (offset - s->flushed >= capacity) {
        spool_write(s, window, half);
        for (i = 0; i < half; i++) {
            window[i] = window[i + half];
            window[i + half] = 0;
        }
    }
    if (offset < s->flushed)
        compile_error("initializer designator reaches back too far");
    return offset - s->flushed;
}
void set_data(int offset, int value)
{
    data[window_index(&data_spool, data, DATA_MAX, offset)] = value;
}
void add_string_byte(int value)
{
    int i = window_index(&string_spool, strings, STRING_MAX, string_size);
    strings[i] = value;
    string_size++;
}
/* adjacent literals are concatenated into the string section; returns the offset */
int add_string_literal(int *length)
{
    int start = string_size;
    int i;
    while (token_kind == KSTR) {
        for (i = 0; i < token_length; i++)
            add_string_byte(token_text[i]);
        next_token();
    }
    add_string_byte(0);
    *length = string_size - start;
    while (string_size & 3)
        add_string_byte(0);
    return start;
}
void init_lexer(void)
{
    char **p = punctuators;
    int i = 0;
    p[i++] = "<<=";
    p[i++] = ">>=";
    p[i++] = "...";
    p[i++] = "->";
    p[i++] = "++";
    p[i++] = "--";
    p[i++] = "<<";
    p[i++] = ">>";
    p[i++] = "<=";
    p[i++] = ">=";
    p[i++] = "==";
    p[i++] = "!=";
    p[i++] = "&&";
    p[i++] = "||";
    p[i++] = "+=";
    p[i++] = "-=";
    p[i++] = "*=";
    p[i++] = "/=";
    p[i++] = "%=";
    p[i++] = "&=";
    p[i++] = "|=";
    p[i++] = "^=";
    data_spool.suffix = ".td";
    data_spool.fd = -1;
    string_spool.suffix = ".ts";
    string_spool.fd = -1;
    reloc_spool.suffix = ".tr";
    reloc_spool.fd = -1;
    define_macro("__SH4CC__", "1");
}
