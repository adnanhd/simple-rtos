#ifndef RTOS_PROP_H
#define RTOS_PROP_H

#include "theft.h"

/* A random sequence of operations; each property decides what kind and
 * arg mean. theft shrinks a failing sequence towards fewer, smaller ops. */
struct op {
    uint8_t kind;
    uint32_t arg;
};

struct op_seq {
    size_t n;
    struct op ops[];
};

struct op_shape {
    uint8_t len_bits;   /* sequence length < 2^len_bits */
    uint8_t kind_bits;
    uint8_t arg_bits;
};

/* Fail the trial when cond is false */
#define PROP_CHECK(cond) do { if (!(cond)) return THEFT_TRIAL_FAIL; } while (0)

/* Run prop over random op sequences; seed from $PROP_SEED or the clock.
 * Returns 0 when every trial passed. */
int prop_check(const char *name, theft_propfun1 *prop,
               const struct op_shape *shape, size_t trials);

#endif /* RTOS_PROP_H */
