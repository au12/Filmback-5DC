/* The few functions of string.h the engine uses, for a build without a C library. */
#ifndef FB_WEB_STRING_H
#define FB_WEB_STRING_H
#include <stddef.h>
void *memcpy(void *to, const void *from, size_t n);
void *memmove(void *to, const void *from, size_t n);
void *memset(void *p, int c, size_t n);
int   memcmp(const void *a, const void *b, size_t n);
#endif
