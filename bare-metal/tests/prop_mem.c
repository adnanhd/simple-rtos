#include "prop.h"
#include "mem.h"

#define MAX_LIVE 64

/* Each live block is filled with its own tag byte, so any write by the
 * allocator into user memory, or any overlap, breaks a later check. */
struct block {
    unsigned char *ptr;
    size_t size;
    unsigned char tag;
};

static bool intact(const struct block *b, size_t upto) {
    for (size_t i = 0; i < upto; i++)
        if (b->ptr[i] != b->tag)
            return false;
    return true;
}

static bool disjoint(const struct block *live, size_t n, size_t skip,
                     const unsigned char *p, size_t size) {
    for (size_t i = 0; i < n; i++) {
        if (i == skip)
            continue;
        if (p < live[i].ptr + live[i].size && live[i].ptr < p + size)
            return false;
    }
    return true;
}

static bool well_placed(const struct block *live, size_t n, size_t skip,
                        const unsigned char *p, size_t size) {
    return p != NULL && (uintptr_t)p % sizeof(long) == 0 &&
           disjoint(live, n, skip, p, size);
}

/* ops: 0-1 malloc(arg + 1), 2 free, 3 realloc(arg + 1). At most
 * 127 x 4 KiB is live, below the 1 MiB heap, so no call may fail. */
static enum theft_trial_res prop_allocator_keeps_blocks_apart(struct theft *t, void *arg) {
    (void)t;
    const struct op_seq *seq = arg;
    struct block live[MAX_LIVE];
    size_t n = 0;
    init_allocator();

    for (size_t k = 0; k < seq->n; k++) {
        const struct op *op = &seq->ops[k];
        size_t size = op->arg + 1;
        if (op->kind <= 1 && n < MAX_LIVE) {
            unsigned char *p = my_malloc(size);
            PROP_CHECK(well_placed(live, n, n, p, size));
            live[n] = (struct block){ p, size, (unsigned char)(k + 1) };
            rt_memset(p, live[n].tag, size);
            n++;
        } else if (op->kind == 2 && n > 0) {
            struct block *b = &live[op->arg % n];
            PROP_CHECK(intact(b, b->size));
            my_free(b->ptr);
            *b = live[--n];
        } else if (op->kind == 3 && n > 0) {
            size_t i = op->arg % n;
            struct block *b = &live[i];
            PROP_CHECK(intact(b, b->size));
            unsigned char *p = my_realloc(b->ptr, size);
            PROP_CHECK(well_placed(live, n, i, p, size));
            b->ptr = p;
            PROP_CHECK(intact(b, b->size < size ? b->size : size));
            b->size = size;
            rt_memset(p, b->tag, size);
        }
    }
    for (size_t i = 0; i < n; i++)
        PROP_CHECK(intact(&live[i], live[i].size));
    return THEFT_TRIAL_PASS;
}

int main(void) {
    struct op_shape shape = { .len_bits = 7, .kind_bits = 2, .arg_bits = 12 };
    return prop_check("allocator keeps live blocks apart and intact",
                      prop_allocator_keeps_blocks_apart, &shape, 500);
}
