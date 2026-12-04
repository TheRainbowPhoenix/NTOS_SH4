#ifndef _ASSERT_H
#define _ASSERT_H
void _assert_fail(const char *expr, const char *file, int line);
#ifdef NDEBUG
#define assert(e) ((void)0)
#else
#define assert(e) ((e) ? (void)0 : _assert_fail(#e, __FILE__, __LINE__))
#endif
#endif
