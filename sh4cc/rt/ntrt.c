/* Runtime for programs run by NTOS (EX-word and HH3 hosts): ntos_entry receives the NtosApi
 * table, builds argc/argv, calls main and provides open/read/write/close/unlink/exit.
 *
 * New NTOS loaders pass a one-shot argv. Picker launches still read <NAME>.ARG in the program's folder
 * (SH4CC.EXE -> SH4CC.ARG; shlink -f exe writes the name into rt_name). "-then X.EXE" in
 * that file starts X.EXE after a successful run, so one tap can compile, link and run.
 *
 * Both hosts allow a single open file, so files here are virtual: the one in use is really
 * open, and switching closes it and later reopens it at the saved position.
 * Native calls move at most 4096 bytes and must not read past the end of a file.
 */
struct ntos_api {
    void (*puts)(char *s);
    int skip1;
    void (*refresh)(void);
    int skip3;
    int skip4;
    int (*getkey)(void);
    int skip6;
    int skip7;
    int skip8;
    int skip9;
    int skip10;
    int (*open)(char *path, int flags);
    int (*read)(int fd, char *to, int n);
    int (*write)(int fd, char *from, int n);
    int (*close)(int fd);
    int skip15;
    int skip16;
    int (*size)(int fd);
    int (*seek)(int fd, int offset, int whence);
    int (*remove)(char *path);
    int skip20;
    int skip21;
    int skip22;
    int skip23;
    int skip24;
    int skip25;
    int skip26;
    int (*launch)(char *path);
};
enum { NT_READ = 1, NT_WRITE = 2, NT_CREATE = 4, NT_CHUNK = 4096 };

#define PATH_LIMIT 80
#define FILE_LIMIT 8
#define ARGUMENT_LIMIT 40
#define ARGUMENT_TEXT 512
#define COLUMNS 60

char rt_name[16] = "@NTNAME"; /* replaced by shlink */
static struct ntos_api *host;
static char file_path[FILE_LIMIT][PATH_LIMIT];
static int file_mode[FILE_LIMIT]; /* 0 free, 1 reading, 2 writing */
static int file_position[FILE_LIMIT];
static int file_length[FILE_LIMIT];
static int active;
static int real_fd; /* active: virtual file index + 1, 0 when none */
static char argument_text[ARGUMENT_TEXT];
static char *arguments[ARGUMENT_LIMIT];
static char screen_line[COLUMNS + 1];
static int column;
static int io_failed;
int rt_saved_sp;

static void screen_newline(void)
{
    screen_line[column] = 0;
    host->puts(screen_line);
    column = 0;
}
static void console(char *s, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        if (s[i] == '\n')
            screen_newline();
        else {
            screen_line[column++] = s[i];
            if (column == COLUMNS)
                screen_newline();
        }
    }
}
static void say(char *s)
{
    int n = 0;
    while (s[n])
        n++;
    console(s, n);
}

/* "name" -> "\fls0\name". Names with two extensions (the compiler's temporary files,
 * "a.obj.td") keep only the last one, so they stay 8.3. */
static int nt_path(char *path, char *out)
{
    int n = 0;
    int i;
    int leaf = 0;
    int first_dot = -1;
    int last_dot = -1;
    if (path[0] != '\\' && path[0] != '/') {
        while ("\\fls0\\"[n]) {
            out[n] = "\\fls0\\"[n];
            n++;
        }
    }
    for (i = 0; path[i]; i++) {
        if (n >= PATH_LIMIT - 1)
            return -1;
        out[n++] = path[i] == '/' ? '\\' : path[i];
    }
    out[n] = 0;
    for (i = 0; i < n; i++) {
        if (out[i] == '\\') {
            leaf = i + 1;
            first_dot = -1;
            last_dot = -1;
        } else if (out[i] == '.') {
            if (first_dot < 0)
                first_dot = i;
            last_dot = i;
        }
    }
    if (first_dot > leaf && first_dot != last_dot) {
        for (i = 0; out[last_dot + i]; i++)
            out[first_dot + i] = out[last_dot + i];
        out[first_dot + i] = 0;
    }
    return 0;
}
static void release_real(void)
{
    if (active && host->close(real_fd) < 0)
        io_failed = 1;
    active = 0;
}
/* make virtual file i the really open one */
static int select_file(int i)
{
    if (active == i + 1)
        return 0;
    release_real();
    real_fd = host->open(file_path[i], file_mode[i] == 2 ? NT_WRITE : NT_READ);
    if (real_fd < 0)
        return -1;
    active = i + 1;
    if (file_position[i] && host->seek(real_fd, file_position[i], 0) < 0)
        return -1;
    return 0;
}
int open(char *path, int flags, int mode)
{
    int slot;
    for (slot = 0; slot < FILE_LIMIT && file_mode[slot]; slot++)
        ;
    if (slot == FILE_LIMIT || nt_path(path, file_path[slot]))
        return -1;
    file_position[slot] = 0;
    file_length[slot] = 0;
    release_real();
    if (flags & 3) {
        if (!host->write || !host->remove) {
            say("this NTOS host cannot write files\n");
            return -1;
        }
        host->remove(file_path[slot]); /* may fail when absent */
        real_fd = host->open(file_path[slot], NT_WRITE | NT_CREATE);
        if (real_fd < 0)
            return -1;
        file_mode[slot] = 2;
    } else {
        real_fd = host->open(file_path[slot], NT_READ);
        if (real_fd < 0)
            return -1;
        file_mode[slot] = 1;
        file_length[slot] = host->size(real_fd);
    }
    active = slot + 1;
    return slot + 3;
}
static int slot_of(int fd)
{
    if (fd < 3 || fd >= 3 + FILE_LIMIT || !file_mode[fd - 3])
        return -1;
    return fd - 3;
}
int read(int fd, char *buffer, int count)
{
    int i = slot_of(fd);
    int done = 0;
    int part;
    int got;
    if (i < 0 || file_mode[i] != 1)
        return -1;
    if (count > file_length[i] - file_position[i])
        count = file_length[i] - file_position[i];
    if (count <= 0)
        return 0;
    if (select_file(i))
        return -1;
    while (done < count) {
        part = count - done;
        if (part > NT_CHUNK)
            part = NT_CHUNK;
        got = host->read(real_fd, buffer + done, part);
        if (got <= 0)
            return -1;
        done += got;
        file_position[i] += got;
    }
    return done;
}
int write(int fd, char *buffer, int count)
{
    int i;
    int done = 0;
    int part;
    int got;
    if (fd == 1 || fd == 2) {
        console(buffer, count);
        return count;
    }
    i = slot_of(fd);
    if (i < 0 || file_mode[i] != 2 || select_file(i))
        return -1;
    while (done < count) {
        part = count - done;
        if (part > NT_CHUNK)
            part = NT_CHUNK;
        got = host->write(real_fd, buffer + done, part);
        if (got <= 0 || got > part)
            return -1;
        done += got;
        file_position[i] += got;
    }
    return done;
}
int close(int fd)
{
    int i = slot_of(fd);
    if (i < 0)
        return -1;
    if (active == i + 1)
        release_real();
    file_mode[i] = 0;
    return io_failed ? -1 : 0;
}
int unlink(char *path)
{
    char native[PATH_LIMIT];
    if (nt_path(path, native) || !host->remove)
        return -1;
    release_real();
    return host->remove(native) < 0 ? -1 : 0;
}

int main(int argc, char **argv);
/* calls main; exit() unwinds to the same frame from any depth */
__asm__ static int rt_run(int argc, char **argv){
    "        mov.l   r8,@-r15"
    "        mov.l   r9,@-r15"
    "        mov.l   r10,@-r15"
    "        mov.l   r11,@-r15"
    "        mov.l   r12,@-r15"
    "        mov.l   r13,@-r15"
    "        mov.l   r14,@-r15"
    "        sts.l   pr,@-r15"
    "        mov.l   @(save,pc),r0"
    "        mov.l   r15,@r0"
    "        mov.l   @(entry,pc),r0"
    "        jsr     @r0"
    "        nop"
    "        lds.l   @r15+,pr"
    "        mov.l   @r15+,r14"
    "        mov.l   @r15+,r13"
    "        mov.l   @r15+,r12"
    "        mov.l   @r15+,r11"
    "        mov.l   @r15+,r10"
    "        mov.l   @r15+,r9"
    "        rts"
    "        mov.l   @r15+,r8"
    "        .align  4"
    "save:   .data.l _rt_saved_sp"
    "entry:  .data.l _main"} __asm__ void exit(int status){"        mov.l   @(save,pc),r0"
                                                           "        mov.l   @r0,r15"
                                                           "        mov     r4,r0"
                                                           "        lds.l   @r15+,pr"
                                                           "        mov.l   @r15+,r14"
                                                           "        mov.l   @r15+,r13"
                                                           "        mov.l   @r15+,r12"
                                                           "        mov.l   @r15+,r11"
                                                           "        mov.l   @r15+,r10"
                                                           "        mov.l   @r15+,r9"
                                                           "        rts"
                                                           "        mov.l   @r15+,r8"
                                                           "        .align  4"
                                                           "save:   .data.l _rt_saved_sp"}

static char then_program[PATH_LIMIT];
static int same_text(char *a, char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}
/* argv[0] is the program name, the rest comes from <NAME>.ARG */
static int file_arguments(char **incoming)
{
    char name[24];
    int n = 0;
    int fd;
    int used = 0;
    int got;
    int i;
    int argc = 1;
    int start;
    arguments[0] = rt_name;
    while (n < 15 && rt_name[n]) {
        name[n] = rt_name[n];
        n++;
    }
    name[n] = '.';
    name[n + 1] = 'A';
    name[n + 2] = 'R';
    name[n + 3] = 'G';
    name[n + 4] = 0;
    if (incoming && incoming[0] && incoming[1]) {
        /* Copy the ephemeral loader vector before using it. Same literal
         * token grammar as .ARG, including the existing -then handoff. */
        for (i = 1; i < ARGUMENT_LIMIT && incoming[i]; i++) {
            int j = 0;
            if (used && used < ARGUMENT_TEXT - 1)
                argument_text[used++] = ' ';
            while (incoming[i][j] && used < ARGUMENT_TEXT - 1)
                argument_text[used++] = incoming[i][j++];
            if (incoming[i][j])
                return -1;
        }
        if (i == ARGUMENT_LIMIT)
            return -1;
    } else {
    if (rt_name[0] == '@')
        return argc;
    fd = open(name, 0, 0);
    if (fd < 0)
        return argc;
    while (used < ARGUMENT_TEXT - 1 &&
           (got = read(fd, argument_text + used, ARGUMENT_TEXT - 1 - used)) > 0)
        used += got;
    close(fd);
    }
    argument_text[used] = 0;
    start = 0;
    for (i = 0; i <= used; i++) {
        if (argument_text[i] == ' ' || argument_text[i] == '\n' || argument_text[i] == '\r' ||
            argument_text[i] == '\t')
            argument_text[i] = 0;
        if (argument_text[i])
            continue;
        if (i > start && argc < ARGUMENT_LIMIT - 1) {
            if (argc > 1 && same_text(arguments[argc - 1], "-then")) {
                nt_path(argument_text + start, then_program);
                argc--;
            } else
                arguments[argc++] = argument_text + start;
        }
        start = i + 1;
    }
    arguments[argc] = 0;
    return argc;
}
int ntos_entry(struct ntos_api *api, char **argv, char **envp)
{
    int argc;
    int status;
    int i;
    host = api; /* the image is reloaded for every run */
    argc = file_arguments(argv);
    if (argc < 0) {
        say("command line too long\n");
        return 1;
    }
    status = rt_run(argc, arguments);
    for (i = 0; i < FILE_LIMIT; i++)
        if (file_mode[i])
            close(i + 3);
    if (io_failed && !status)
        status = 1;
    if (column)
        screen_newline();
    if (!status && then_program[0]) {
        if (host->launch(then_program))
            return status;
        say("cannot start the -then program\n");
        status = 1;
    }
    say(status ? "failed - press a key\n" : "done - press a key\n");
    host->getkey();
    return status;
}
