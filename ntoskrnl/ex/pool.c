/* Pool: first-fit free list with coalescing, grown one chunk at a time. */
#include <ntosp.h>

typedef struct block { struct block *next; ULONG size, free, tag; } BLOCK;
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
                *n = (BLOCK){ b->next, (ULONG)(b->size - Size - sizeof(BLOCK)), 1, 0 };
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
        *c = (BLOCK){ head, (ULONG)(pages * PAGE_SIZE - sizeof(BLOCK)), 1, 0 };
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
        while (x->free && x->next && x->next->free && (char *)(x + 1) + x->size == (char *)x->next) {
            x->size += sizeof(BLOCK) + x->next->size;
            x->next = x->next->next;
        }
}
