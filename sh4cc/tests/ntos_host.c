/* A stand-in NTOS host for sh4sim: loads a PE like exword/pe_runner.cpp does and offers the
 * NtosApi calls rt/ntrt.c uses, with the host's restrictions (one open file, 4096-byte
 * transfers, no reads past the end of a file, launch depth 2).
 *   sim: ntos_host program.exe     (files are relative to the current directory)
 */
int open(char *path, int flags, int mode);
int read(int fd, char *buffer, int count);
int write(int fd, char *buffer, int count);
int close(int fd);
void exit(int status);
int unlink(char *path);
__asm__ int lseek(int fd, int offset, int whence){"        mov     #8,r3"
                                                  "        trapa   #34"
                                                  "        rts"
                                                  "        nop"}
#define FILE_AREA 0x8C400000
#define IMAGE_AREA 0x8C800000
#define IMAGE_LIMIT 0x000EA000

void say(char *s)
{
    int n = 0;
    while (s[n])
        n++;
    write(1, s, n);
}
void die(char *s)
{
    say("ntos_host: ");
    say(s);
    say("\n");
    exit(9);
}
int busy;
int busy_fd;
int busy_reading;
int depth;
char next_name[80];
int opens;
int api_table[64];

char *leaf_of(char *path)
{
    int i = 0;
    while (path[i] == '\\')
        i++;
    if (path[i] != 'f' || path[i + 1] != 'l' || path[i + 2] != 's' || path[i + 3] != '0' ||
        path[i + 4] != '\\')
        return 0;
    path += i + 5;
    for (i = 0; path[i]; i++)
        if (path[i] == '\\')
            path[i] = '/';
    return path;
}
void host_puts(char *s)
{
    say("| ");
    say(s);
    say("\n");
}
void host_nothing(void)
{
}
int host_getkey(void)
{
    return 0;
}
int host_open(char *path, int flags)
{
    int fd;
    char *name = leaf_of(path);
    if (!name)
        return -2;
    if (flags != 1 && flags != 2 && flags != 6)
        return -5;
    if (busy)
        return -16;
    fd = open(name, flags == 1 ? 0 : 1, 420);
    if (fd < 0 && flags == 6)
        fd = open(name, 577, 420);
    if (fd < 0)
        return -14;
    busy = 1;
    busy_fd = fd;
    busy_reading = flags == 1;
    opens++;
    return 0x100 + fd;
}
int check(int token)
{
    return busy && token == 0x100 + busy_fd;
}
int host_read(int token, char *to, int n)
{
    int here;
    int end;
    if (!check(token) || !busy_reading || n > 4096)
        return -2;
    here = lseek(busy_fd, 0, 1);
    end = lseek(busy_fd, 0, 2);
    lseek(busy_fd, here, 0);
    if (n > end - here)
        return -1;
    return read(busy_fd, to, n);
}
int host_write(int token, char *from, int n)
{
    if (!check(token) || busy_reading || n > 4096)
        return -2;
    return write(busy_fd, from, n);
}
int host_close(int token)
{
    if (!check(token))
        return -2;
    busy = 0;
    return close(busy_fd);
}
int host_size(int token)
{
    int here;
    int end;
    if (!check(token))
        return -1;
    here = lseek(busy_fd, 0, 1);
    end = lseek(busy_fd, 0, 2);
    lseek(busy_fd, here, 0);
    return end;
}
int host_seek(int token, int offset, int whence)
{
    if (!check(token))
        return -1;
    return lseek(busy_fd, offset, whence);
}
int host_remove(char *path)
{
    char *name = leaf_of(path);
    if (!name || busy)
        return -2;
    return unlink(name) < 0 ? -14 : 0;
}
int host_launch(char *path)
{
    int i;
    char *name = leaf_of(path);
    if (!name || depth >= 2 || next_name[0])
        return 0;
    for (i = 0; name[i] && i < 79; i++)
        next_name[i] = name[i];
    next_name[i] = 0;
    return 1;
}

int le32(char *p)
{
    return (p[0] & 255) | ((p[1] & 255) << 8) | ((p[2] & 255) << 16) | ((p[3] & 255) << 24);
}
int le16(char *p)
{
    return (p[0] & 255) | ((p[1] & 255) << 8);
}
/* returns the entry address */
int load(char *path)
{
    char *file = (char *)FILE_AREA;
    char *image = (char *)IMAGE_AREA;
    char *h;
    char *section;
    char *block;
    char *word;
    int fd;
    int size = 0;
    int got;
    int i;
    int k;
    int sections;
    int image_size;
    int base;
    int delta;
    int at;
    int end;
    int entry;
    int value;
    int e;
    fd = open(path, 0, 0);
    if (fd < 0)
        die("cannot open program");
    while ((got = read(fd, file + size, 4096)) > 0)
        size += got;
    close(fd);
    if (file[0] != 'M' || file[1] != 'Z')
        die("no MZ");
    h = file + le32(file + 0x3C);
    if (h[0] != 'P' || h[1] != 'E' || le16(h + 4) != 0x01A8)
        die("not an SH4BE PE");
    sections = le16(h + 6);
    image_size = le32(h + 24 + 56);
    base = le32(h + 24 + 28);
    if (image_size > IMAGE_LIMIT)
        die("image too large for the arena");
    for (i = 0; i < image_size; i++)
        image[i] = 0;
    for (i = 0; i < le32(h + 24 + 60); i++)
        image[i] = file[i];
    section = h + 24 + le16(h + 20);
    for (i = 0; i < sections; i++, section += 40) {
        if (le32(section + 20) + le32(section + 16) > size ||
            le32(section + 12) + le32(section + 8) > image_size)
            die("bad section");
        for (k = 0; k < le32(section + 16); k++)
            image[le32(section + 12) + k] = file[le32(section + 20) + k];
    }
    delta = IMAGE_AREA - base;
    at = le32(h + 24 + 136);
    end = at + le32(h + 24 + 140);
    while (at < end) {
        block = image + at;
        value = le32(block + 4);
        if (value < 8 || (value & 3))
            die("bad relocation block");
        for (k = 8; k < value; k += 2) {
            e = le16(block + k);
            if (!(e >> 12))
                continue;
            if (e >> 12 != 3)
                die("relocation type");
            word = image + le32(block) + (e & 4095);
            *(int *)word = *(int *)word + delta;
        }
        at += value;
    }
    entry = IMAGE_AREA + le32(h + 24 + 16);
    return entry;
}
int call(int entry, int *api, char **argv)
{
    int (*f)(int *, char **, char **) = (int (*)(int *, char **, char **))entry;
    return f(api, argv, 0);
}
int main(int argc, char **argv)
{
    int status;
    int i;
    char program[80];
    api_table[0] = (int)host_puts;
    api_table[2] = (int)host_nothing;
    api_table[5] = (int)host_getkey;
    api_table[11] = (int)host_open;
    api_table[12] = (int)host_read;
    api_table[13] = (int)host_write;
    api_table[14] = (int)host_close;
    api_table[17] = (int)host_size;
    api_table[18] = (int)host_seek;
    api_table[19] = (int)host_remove;
    api_table[27] = (int)host_launch;
    for (i = 0; argv[1][i] && i < 79; i++)
        program[i] = argv[1][i];
    program[i] = 0;
    while (1) {
        next_name[0] = 0;
        status = call(load(program), api_table, depth ? 0 : argv + 1);
        say("[");
        say(program);
        say(status ? " failed]\n" : " ok]\n");
        if (busy)
            die("program left a file open");
        if (status || !next_name[0])
            break;
        for (i = 0; next_name[i]; i++)
            program[i] = next_name[i];
        program[i] = 0;
        depth++;
    }
    return status;
}
