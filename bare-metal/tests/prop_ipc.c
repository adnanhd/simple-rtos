#include "prop.h"
#include "ipc.h"
#include "mem.h"
#include "scheduler.h"

/* Host stubs; no op here blocks, so task_yield is never reached */
uint32_t irq_disable(void) { return 0; }
void irq_restore(uint32_t flags) { (void)flags; }
void task_yield(void) { }

#define MAX_CAPACITY 8

/* ops: kind 0 sends arg if there is room, kind 1 receives if not empty;
 * the queue must hand back exactly what a plain FIFO array would. The
 * first op's arg sets the capacity. */
static enum theft_trial_res prop_queue_matches_fifo(struct theft *t, void *arg) {
    (void)t;
    const struct op_seq *seq = arg;
    size_t capacity = seq->n ? seq->ops[0].arg % MAX_CAPACITY + 1 : 1;
    uintptr_t model[MAX_CAPACITY];
    size_t count = 0;
    IPC_t q;
    init_allocator();
    scheduler_init();
    PROP_CHECK(ipc_init(&q, capacity) == 0);

    for (size_t k = 0; k < seq->n; k++) {
        const struct op *op = &seq->ops[k];
        if (op->kind == 0 && count < capacity) {
            ipc_send(&q, (void *)(uintptr_t)op->arg);
            model[count++] = op->arg;
        } else if (op->kind == 1 && count > 0) {
            void *msg;
            ipc_receive(&q, &msg);
            PROP_CHECK((uintptr_t)msg == model[0]);
            for (size_t i = 1; i < count; i++)
                model[i - 1] = model[i];
            count--;
        }
        PROP_CHECK(q.count == count);
        PROP_CHECK(q.waitingConsumers == NULL && q.waitingProducers == NULL);
    }
    ipc_destroy(&q);
    return THEFT_TRIAL_PASS;
}

int main(void) {
    struct op_shape shape = { .len_bits = 7, .kind_bits = 1, .arg_bits = 16 };
    return prop_check("ipc queue behaves as a bounded FIFO",
                      prop_queue_matches_fifo, &shape, 500);
}
