/* RtlCreateHeap and friends: first fit with coalescing on free. All state
 * lives inside the heap, because ntdll's own .data is shared by every
 * process. A heap is not locked: give each thread its own, or serialise. */
#include <ntdll.h>

#define BUSY 1u
typedef struct block { ULONG size, previous; } BLOCK;     /* size includes this header */
typedef struct segment { struct segment *next; ULONG bytes; } SEGMENT;
typedef struct { ULONG magic, grow; SEGMENT first; } HEAP;
#define MAGIC 0x48656170u

static void *pages(SIZE_T bytes)
{
    PVOID base = 0;
    SIZE_T size = bytes;
    return NT_SUCCESS(NtAllocateVirtualMemory(NtCurrentProcess(), &base, 0, &size,
                                              MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)) ? base : 0;
}
static void release(void *base)
{
    SIZE_T size = 0;
    NtFreeVirtualMemory(NtCurrentProcess(), &base, &size, MEM_RELEASE);
}
/* one free block and an end marker */
static void format(char *from, ULONG bytes)
{
    BLOCK *b = (BLOCK *)from, *end = (BLOCK *)(from + bytes - sizeof(BLOCK));
    b->size = bytes - sizeof(BLOCK);
    b->previous = 0;
    end->size = BUSY;
    end->previous = b->size;
}
PVOID RtlCreateHeap(ULONG Flags, PVOID Base, SIZE_T Reserve, SIZE_T Commit, PVOID Lock, PVOID Parameters)
{
    UNREFERENCED(Flags); UNREFERENCED(Base); UNREFERENCED(Lock); UNREFERENCED(Parameters);
    SIZE_T bytes = PAGE_ALIGN_UP(Reserve > Commit ? Reserve : Commit ? Commit : 4 * PAGE_SIZE);
    HEAP *h = pages(bytes);
    if (!h) return 0;
    h->magic = MAGIC;
    h->grow = 4 * PAGE_SIZE;
    h->first.next = 0;
    h->first.bytes = (ULONG)bytes - (ULONG)sizeof(HEAP);
    format((char *)(h + 1), h->first.bytes);
    return h;
}
static BLOCK *start(HEAP *h, SEGMENT *s) { return (BLOCK *)(s == &h->first ? (char *)(h + 1) : (char *)(s + 1)); }
PVOID RtlAllocateHeap(PVOID Handle, ULONG Flags, SIZE_T Size)
{
    HEAP *h = Handle;
    if (!h || h->magic != MAGIC || Size > 0x1000000) return 0;
    ULONG need = (ULONG)((Size + sizeof(BLOCK) + 7) & ~(SIZE_T)7);
    if (need < 16) need = 16;
    for (SEGMENT *s = &h->first;;) {
        for (BLOCK *b = start(h, s); (b->size & ~BUSY) != 0; b = (BLOCK *)((char *)b + (b->size & ~BUSY))) {
            if ((b->size & BUSY) || b->size < need) continue;
            if (b->size - need >= 16) {
                BLOCK *rest = (BLOCK *)((char *)b + need), *next = (BLOCK *)((char *)b + b->size);
                rest->size = b->size - need;
                rest->previous = need;
                next->previous = rest->size;
                b->size = need;
            }
            b->size |= BUSY;
            if (Flags & HEAP_ZERO_MEMORY) memset(b + 1, 0, (b->size & ~BUSY) - sizeof(BLOCK));
            return b + 1;
        }
        if (!s->next) {
            ULONG bytes = (ULONG)PAGE_ALIGN_UP(need + sizeof(SEGMENT) + sizeof(BLOCK));
            if (bytes < h->grow) bytes = h->grow;
            SEGMENT *more = pages(bytes);
            if (!more) return 0;
            more->next = 0;
            more->bytes = bytes - (ULONG)sizeof(SEGMENT);
            format((char *)(more + 1), more->bytes);
            s->next = more;
        }
        s = s->next;
    }
}
BOOLEAN RtlFreeHeap(PVOID Handle, ULONG Flags, PVOID Memory)
{
    HEAP *h = Handle;
    UNREFERENCED(Flags);
    if (!h || h->magic != MAGIC || !Memory) return FALSE;
    BLOCK *b = (BLOCK *)Memory - 1;
    if (!(b->size & BUSY)) return FALSE;
    b->size &= ~BUSY;
    BLOCK *next = (BLOCK *)((char *)b + b->size);
    if (!(next->size & BUSY) && next->size) b->size += next->size;
    if (b->previous) {
        BLOCK *before = (BLOCK *)((char *)b - b->previous);
        if (!(before->size & BUSY)) before->size += b->size, b = before;
    }
    ((BLOCK *)((char *)b + b->size))->previous = b->size;
    return TRUE;
}
PVOID RtlDestroyHeap(PVOID Handle)
{
    HEAP *h = Handle;
    if (!h || h->magic != MAGIC) return Handle;
    for (SEGMENT *s = h->first.next, *next; s; s = next) next = s->next, release(s);
    h->magic = 0;
    release(h);
    return 0;
}
