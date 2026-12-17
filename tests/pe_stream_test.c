/* No SH CPU needed: verify the bounded header and section reader contract. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <peload.h>

static UCHAR file[0x4200], image[0x3000];
static unsigned reads;
static int fail_read;

static void put16(ULONG at, ULONG n) { file[at] = n; file[at + 1] = n >> 8; }
static void put32(ULONG at, ULONG n) { put16(at, n); put16(at + 2, n >> 16); }

static NTSTATUS reader(void *ctx, ULONG at, void *dest, ULONG length)
{
    (void)ctx;
    assert(at == 0x4000 && length == 0x200);
    reads++;
    if (fail_read) return STATUS_END_OF_FILE;
    memcpy(dest, file + at, length);
    return STATUS_SUCCESS;
}

int main(void)
{
    ULONG nt = 0x80, opt = nt + 24, sec = opt + 224;
    file[0] = 'M'; file[1] = 'Z'; put32(0x3c, nt);
    memcpy(file + nt, "PE\0\0", 4);
    put16(nt + 4, 0x1a8); put16(nt + 6, 1); put16(nt + 20, 224);
    put16(opt, 0x10b); put32(opt + 16, 0x1000);
    put32(opt + 56, sizeof(image)); put32(opt + 60, 0x200);
    put32(sec + 8, 0x2000); put32(sec + 12, 0x1000);
    put32(sec + 16, 0x200); put32(sec + 20, 0x4000);
    memset(file + 0x4000, 0x5a, 0x200);
    ULONG_PTR entry = 0;
    UCHAR map[1];
    assert(pe_image_live(file, 0x1000, map, sizeof(map)) == 2 && map[0] == 3);
    memset(image, 0xcc, sizeof(image));
    assert(NT_SUCCESS(pe_load_stream(file, 0x1000, sizeof(file), image, 0, 0, &entry, map, reader, 0)));
    assert(reads == 1 && entry == (ULONG_PTR)(image + 0x1000));
    assert(image[0x1000] == 0x5a && image[0x11ff] == 0x5a && image[0x1200] == 0);
    assert(image[0x2000] == 0xcc);   /* untouched demand-zero BSS page */
    fail_read = 1;
    assert(pe_load_stream(file, 0x1000, sizeof(file), image, 0, 0, &entry, map, reader, 0) == STATUS_END_OF_FILE);
    assert(pe_load_stream(file, 0x1000, sizeof(file)-1, image, 0, 0, &entry, map, reader, 0) == STATUS_INVALID_IMAGE_FORMAT);
    assert(reads == 2);
    puts("PASS streaming PE: exact section reads, untouched BSS, short read and malformed range rejection");
    return 0;
}
