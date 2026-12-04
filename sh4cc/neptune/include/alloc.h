#ifndef _ALLOC_H
#define _ALLOC_H
#include <stdlib.h>
unsigned long coreleft(void);
#define farmalloc malloc
#define farfree free
#define farcalloc calloc
#define farrealloc realloc
#define farcoreleft coreleft
#endif
