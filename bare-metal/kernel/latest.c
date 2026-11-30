#include "latest.h"
#include "irq.h"

void latest_init(Latest_t *l, void *storage, size_t size) {
    l->value = storage;
    l->size = size;
    l->version = 0;
}

void latest_put(Latest_t *l, const void *value) {
    uint32_t flags = irq_disable();
    rt_memcpy(l->value, value, l->size);
    l->version++;
    irq_restore(flags);
}

uint32_t latest_get(Latest_t *l, void *out) {
    uint32_t flags = irq_disable();
    rt_memcpy(out, l->value, l->size);
    uint32_t version = l->version;
    irq_restore(flags);
    return version;
}
