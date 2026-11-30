#include "types.h"

/* GCC emits calls to these for struct copies and zeroing, even freestanding */
void *memcpy(void *dest, const void *src, size_t n) {
    return rt_memcpy(dest, src, n);
}

void *memset(void *s, int c, size_t n) {
    return rt_memset(s, c, n);
}
