#include <stdlib.h>
#include "prop.h"

static enum theft_alloc_res op_seq_alloc(struct theft *t, void *env, void **output) {
    const struct op_shape *shape = env;
    size_t n = (size_t)theft_random_bits(t, shape->len_bits);
    struct op_seq *seq = malloc(sizeof(*seq) + n * sizeof(struct op));
    if (!seq)
        return THEFT_ALLOC_ERROR;
    seq->n = n;
    for (size_t i = 0; i < n; i++) {
        seq->ops[i].kind = (uint8_t)theft_random_bits(t, shape->kind_bits);
        seq->ops[i].arg = (uint32_t)theft_random_bits(t, shape->arg_bits);
    }
    *output = seq;
    return THEFT_ALLOC_OK;
}

static void op_seq_print(FILE *f, const void *instance, void *env) {
    (void)env;
    const struct op_seq *seq = instance;
    fprintf(f, "%zu ops:", seq->n);
    for (size_t i = 0; i < seq->n; i++)
        fprintf(f, " %u:%u", seq->ops[i].kind, seq->ops[i].arg);
    fprintf(f, "\n");
}

int prop_check(const char *name, theft_propfun1 *prop,
               const struct op_shape *shape, size_t trials) {
    const char *seed_env = getenv("PROP_SEED");
    struct theft_type_info info = {
        .alloc = op_seq_alloc,
        .free = theft_generic_free_cb,
        .print = op_seq_print,
        .autoshrink_config = { .enable = true },
        .env = (void *)shape,
    };
    struct theft_run_config config = {
        .name = name,
        .prop1 = prop,
        .type_info = { &info },
        .trials = trials,
        .seed = seed_env ? strtoull(seed_env, NULL, 0) : theft_seed_of_time(),
    };
    return theft_run(&config) == THEFT_RUN_PASS ? 0 : 1;
}
