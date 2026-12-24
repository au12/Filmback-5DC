/*
 * lib.c - text, numbers, and the processor's data cache.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "app.h"

int len(const char *s) { int n = 0; while (s[n]) n++; return n; }

int same(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static int up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

int compare(const char *a, const char *b)
{
    while (*a && up(*a) == up(*b)) { a++; b++; }
    return up(*a) - up(*b);
}

void copy(char *to, const char *s, int room)
{
    int i;
    for (i = 0; i < room - 1 && s[i]; i++) to[i] = s[i];
    for (; i < room; i++) to[i] = 0;
}

/* A small printf: %s %c %d %u %x, a width, and zeros in front. Never writes
 * past room, and always ends the text. */
int put_list(char *out, int room, const char *f, va_list ap)
{
    int n = 0;
#define OUT(ch) do { if (n < room - 1) out[n++] = (char)(ch); } while (0)
    if (room < 1) return 0;
    for (; *f; f++) {
        char t[12]; int k = 0, zero = 0, wide = 0, minus = 0; uint32_t v; const char *s;
        if (*f != '%') { OUT(*f); continue; }
        f++;
        if (*f == '0') zero = 1;
        while (*f >= '0' && *f <= '9') wide = wide * 10 + *f++ - '0';
        switch (*f) {
        case 's':
            for (s = va_arg(ap, const char *); *s; s++, wide--) OUT(*s);
            while (wide-- > 0) OUT(' ');
            break;
        case 'c': OUT(va_arg(ap, int)); break;
        case 'd': case 'u': case 'x':
            v = va_arg(ap, uint32_t);
            if (*f == 'd' && (int32_t)v < 0) { minus = 1; v = 0u - v; }
            do {
                uint32_t b = *f == 'x' ? 16 : 10;
                t[k++] = "0123456789ABCDEF"[v % b]; v /= b;
            } while (v);
            if (minus && zero) OUT('-');
            while (wide-- > k + minus) OUT(zero ? '0' : ' ');
            if (minus && !zero) OUT('-');
            while (k) OUT(t[--k]);
            break;
        case 0: f--; break;
        default: OUT(*f);
        }
    }
    out[n] = 0;
    return n;
}

int put(char *out, int room, const char *f, ...)
{
    va_list ap; int n;
    va_start(ap, f);
    n = put_list(out, room, f, ap);
    va_end(ap);
    return n;
}

uint32_t crc32(const void *p, uint32_t n)
{
    static const uint32_t t[16] = {
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
        0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
    const uint8_t *b = p; uint32_t c = ~0u;
    while (n--) { c ^= *b++; c = c >> 4 ^ t[c & 15]; c = c >> 4 ^ t[c & 15]; }
    return ~c;
}

#ifndef FB_WEB                          /* only the camera has these */
/* Two tasks may change the same word; an interrupt could switch between
 * them halfway. */
void cli_and(volatile uint32_t *v, uint32_t mask)
{
    uint32_t c, off;
    __asm__ volatile ("mrs %0, cpsr\n orr %1, %0, #0x80\n msr cpsr_c, %1" : "=r"(c), "=r"(off) : : "memory");
    *v &= mask;
    __asm__ volatile ("msr cpsr_c, %0" : : "r"(c) : "memory");
}
void cli_or(volatile uint32_t *v, uint32_t mask)
{
    uint32_t c, off;
    __asm__ volatile ("mrs %0, cpsr\n orr %1, %0, #0x80\n msr cpsr_c, %1" : "=r"(c), "=r"(off) : : "memory");
    *v |= mask;
    __asm__ volatile ("msr cpsr_c, %0" : : "r"(c) : "memory");
}

/* ------------------------------------------------------------ the cache */

#define LINES(op) \
    uint32_t a = (uint32_t)p & ~31u, e = (uint32_t)p + n; \
    for (; a < e; a += 32) __asm__ volatile ("mcr p15, 0, %0, " op : : "r"(a) : "memory"); \
    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" : : "r"(0) : "memory")

void cache_clean(const void *p, uint32_t n)  { LINES("c7, c10, 1"); }
void cache_drop(void *p, uint32_t n)         { LINES("c7, c14, 1"); }
void cache_forget(void *p, uint32_t n)       { LINES("c7, c6, 1"); }
#endif

/* ----------------------------------- what the compiler expects to exist */

void *memcpy(void *d, const void *s, size_t n)
{
    uint8_t *a = d; const uint8_t *b = s;
    if (!(((uintptr_t)a | (uintptr_t)b) & 3)) {
        uint32_t *x = (uint32_t *)(void *)a; const uint32_t *y = (const uint32_t *)(const void *)b;
        for (; n >= 16; n -= 16, x += 4, y += 4) {
            uint32_t p = y[0], q = y[1], r = y[2], t = y[3];
            x[0] = p; x[1] = q; x[2] = r; x[3] = t;
        }
        for (; n >= 4; n -= 4) *x++ = *y++;
        a = (uint8_t *)x; b = (const uint8_t *)y;
    }
    while (n--) *a++ = *b++;
    return d;
}

void *memmove(void *d, const void *s, size_t n)
{
    uint8_t *a = d; const uint8_t *b = s;
    if (a <= b || a >= b + n) return memcpy(d, s, n);
    while (n--) a[n] = b[n];
    return d;
}

void *memset(void *d, int c, size_t n)
{
    uint8_t *a = d;
    while (n && ((uintptr_t)a & 3)) { *a++ = (uint8_t)c; n--; }
    for (; n >= 4; n -= 4, a += 4) *(uint32_t *)(void *)a = (uint8_t)c * 0x01010101u;
    while (n--) *a++ = (uint8_t)c;
    return d;
}

int memcmp(const void *x, const void *y, size_t n)
{
    const uint8_t *a = x, *b = y;
    for (; n; n--, a++, b++) if (*a != *b) return *a - *b;
    return 0;
}
