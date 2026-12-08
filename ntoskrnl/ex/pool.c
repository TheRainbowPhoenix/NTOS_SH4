/* Pool: first-fit free list with coalescing, grown one chunk at a time. */
#include <ntosp.h>

typedef struct block { struct block *next; ULONG size, free, tag, chunk; } BLOCK;   /* chunk: pages of the chunk this block starts, else 0 */
static BLOCK *head;
#define CHUNK_PAGES 4

PVOID ExAllocatePoolWithTag(ULONG Size, ULONG Tag)
{
    if (!Size) return 0;
    Size = (Size + 15) & ~15u;
    for (int pass = 0; pass < 2; pass++) {
        for (BLOCK *b = head; b; b = b->next) {
            if (!b->free || b->size < Size) continue;
            if (b->size >= Size + sizeof(BLOCK) + 16) {
                BLOCK *n = (BLOCK *)((char *)(b + 1) + Size);
                *n = (BLOCK){ b->next, (ULONG)(b->size - Size - sizeof(BLOCK)), 1, 0, 0 };
                b->next = n;
                b->size = Size;
            }
            b->free = 0;
            b->tag = Tag;
            memset(b + 1, 0, b->size);
            return b + 1;
        }
        ULONG pages = (ULONG)(PAGE_ALIGN_UP(Size + sizeof(BLOCK)) / PAGE_SIZE);
        if (pages < CHUNK_PAGES) pages = CHUNK_PAGES;
        BLOCK *c = MmAllocatePages(pages);
        if (!c) return 0;
        *c = (BLOCK){ head, (ULONG)(pages * PAGE_SIZE - sizeof(BLOCK)), 1, 0, pages };
        head = c;
    }
    return 0;
}
void ExFreePool(PVOID p)
{
    if (!p) return;
    BLOCK *b = (BLOCK *)p - 1;
    if (b->free) KeBugCheck(0xC2, (ULONG_PTR)p, b->tag, 0);
    b->free = 1;
    for (BLOCK *x = head; x; x = x->next)
        while (x->free && x->next && x->next->free && !x->next->chunk && (char *)(x + 1) + x->size == (char *)x->next) {
            x->size += sizeof(BLOCK) + x->next->size;
            x->next = x->next->next;
        }
}

/* Give the memory manager the chunks that hold nothing: the pool only grew, so a build that wrote and freed a few
 * hundred KiB of file buffers left them here, out of reach of a thread stack or an image that needs a contiguous run.
 * Returns the pages handed back. */
ULONG ExTrimPool(void)
{
    ULONG freed = 0;
    for (BLOCK **link = &head; *link;) {
        BLOCK *x = *link;
        if (x->chunk && x->free && x->size + sizeof(BLOCK) == x->chunk * PAGE_SIZE) {
            *link = x->next;
            freed += x->chunk;
            MmFreePages(x, x->chunk);
        } else link = &x->next;
    }
    return freed;
}
