#ifndef RTOS_LATEST_H
#define RTOS_LATEST_H

#include "types.h"

/* The latest value of something one task produces and others read, such
 * as model weights or a clock estimate. A put replaces it and a get copies
 * out a whole value, never half of an old and half of a new one. Copies
 * run with IRQs off, so values should stay small (a few hundred bytes). */
typedef struct {
    void *value;        /* size bytes given by the caller, holding the initial value */
    size_t size;
    uint32_t version;   /* puts so far */
} Latest_t;

void latest_init(Latest_t *l, void *storage, size_t size);
void latest_put(Latest_t *l, const void *value);
/* Copy the value into out; returns its version, 0 for the initial value */
uint32_t latest_get(Latest_t *l, void *out);

#endif /* RTOS_LATEST_H */
