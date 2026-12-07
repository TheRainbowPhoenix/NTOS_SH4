#ifndef _STDIO_H
#define _STDIO_H
#include <stddef.h>
#define EOF (-1)
#define BUFSIZ 512
#define FILENAME_MAX 80
#define FOPEN_MAX 16
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
struct _FILE {
    int fd, flags, pos, len, unget, offset;
    char *buf;
    int bufsize;
};
typedef struct _FILE FILE;
extern FILE _streams[3];
int fileno(FILE *f);
#define stdin (&_streams[0])
#define stdout (&_streams[1])
#define stderr (&_streams[2])
FILE *fopen(const char *name, const char *mode);
FILE *freopen(const char *name, const char *mode, FILE *f);
int fclose(FILE *f);
int fflush(FILE *f);
size_t fread(void *p, size_t size, size_t n, FILE *f);
size_t fwrite(const void *p, size_t size, size_t n, FILE *f);
int fgetc(FILE *f);
int fputc(int c, FILE *f);
int ungetc(int c, FILE *f);
char *fgets(char *s, int n, FILE *f);
int fputs(const char *s, FILE *f);
int fseek(FILE *f, long offset, int whence);
long ftell(FILE *f);
void rewind(FILE *f);
int feof(FILE *f);
int ferror(FILE *f);
void clearerr(FILE *f);
int getc(FILE *f);
int putc(int c, FILE *f);
int getchar(void);
int putchar(int c);
char *gets(char *s);
int puts(const char *s);
int remove(const char *name);
int unlink(const char *name);
int rename(const char *from, const char *to);
void perror(const char *s);
void setbuf(FILE *f, char *buf);
int printf(const char *format, ...);
int fprintf(FILE *f, const char *format, ...);
int sprintf(char *s, const char *format, ...);
int snprintf(char *s, size_t n, const char *format, ...);
int vprintf(const char *format, char *ap);
int vfprintf(FILE *f, const char *format, char *ap);
int vsprintf(char *s, const char *format, char *ap);
int vsnprintf(char *s, size_t n, const char *format, char *ap);
int vsscanf(const char *s, const char *format, char *ap);
int scanf(const char *format, ...);
int fscanf(FILE *f, const char *format, ...);
int sscanf(const char *s, const char *format, ...);
#endif
