/* Original bounded serial command-line handoff. No filesystem sidecars.
 * New loaders pass a non-null argv vector even for a normal picker launch.
 * Older loaders pass NULL; only the new shell may call the appended slot.
 */
#ifndef NT_LAUNCH_ARGS_H
#define NT_LAUNCH_ARGS_H
#define NT_LAUNCH_ARGS_SLOT 89
#define NT_LAUNCH_TEXT 128
#define NT_LAUNCH_ARGV 40

static inline int nt_launch_space(char c)
{
    return c == ' ' || c == '\t';
}

/* The initial grammar is deliberately literal, whitespace-separated ASCII.
 * No quotes, pipes, redirection or command substitution. */
static inline int nt_launch_copy(char out[NT_LAUNCH_TEXT], const char *in)
{
    unsigned n = 0, words = 0;
    int word = 0;
    if (!in)
        return 0;
    for (; n < NT_LAUNCH_TEXT; ++n) {
        char ch = in[n];
        if (!ch) {
            out[n] = 0;
            return 1;
        }
        if ((!nt_launch_space(ch) && ((unsigned char)ch < 32 || (unsigned char)ch > 126)) ||
            ch == '|' || ch == '&' || ch == '<' || ch == '>' || ch == ';' ||
            ch == '"' || ch == '\'' || ch == '`')
            break;
        if (nt_launch_space(ch))
            word = 0;
        else if (!word) {
            word = 1;
            if (++words >= NT_LAUNCH_ARGV - 1)
                break;
        }
        out[n] = ch;
    }
    out[0] = 0;
    return 0;
}

typedef struct {
    char text[NT_LAUNCH_TEXT];
    char *argv[NT_LAUNCH_ARGV];
} NT_LAUNCH_ARGS;

/* Own the backing storage until the child returns. Never copy this struct
 * after splitting: its vector points into its own text buffer. */
static inline void nt_launch_prepare(NT_LAUNCH_ARGS *a, char *program, const char *text)
{
    unsigned n = 1, i = 0;
    a->argv[0] = program;
    if (nt_launch_copy(a->text, text)) {
        while (a->text[i]) {
            while (nt_launch_space(a->text[i]))
                ++i;
            if (!a->text[i])
                break;
            a->argv[n++] = a->text + i;
            while (a->text[i] && !nt_launch_space(a->text[i]))
                ++i;
            if (a->text[i])
                a->text[i++] = 0;
        }
    }
    a->argv[n] = 0;
}
#endif
