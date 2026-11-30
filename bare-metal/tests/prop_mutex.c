#include "prop.h"
#include "mutex.h"
#include "scheduler.h"
#include "host_kernel.h"

/* Host stubs; the stub yield only counts, the task stays where it is */
void task_yield(void) { }

#define NTASKS 6

struct model {
    int owner;              /* -1: free */
    int fifo[NTASKS];
    int nwait;
};

static uint8_t expected_priority(const struct model *m, const TCB_t *pool, int i) {
    uint8_t p = pool[i].base_priority;
    if (i != m->owner)
        return p;
    for (int k = 0; k < m->nwait; k++)
        p = pool[m->fifo[k]].base_priority < p ? pool[m->fifo[k]].base_priority : p;
    return p;
}

static bool agrees(const struct model *m, const Mutex_t *mx, TCB_t *pool) {
    if (mx->owner != (m->owner < 0 ? NULL : &pool[m->owner]))
        return false;
    const TCB_t *w = mx->waiting;
    for (int k = 0; k < m->nwait; k++, w = w->next)
        if (w != &pool[m->fifo[k]] || w->state != TASK_STATE_BLOCKED)
            return false;
    if (w != NULL)
        return false;
    for (int i = 0; i < NTASKS; i++)
        if (pool[i].priority != expected_priority(m, pool, i))
            return false;
    return true;
}

/* ops: kind 0 lock, kind 1 unlock, by task arg % NTASKS (skipped when the
 * task is blocked, already owns it, or does not own it for unlock); base
 * priority of task i is (arg / NTASKS of the first op + i) % 7. The owner
 * must always run at the best priority among itself and its waiters, every
 * other task at its own, and waiters get the mutex in arrival order. */
static enum theft_trial_res prop_mutex_matches_model(struct theft *t, void *arg) {
    (void)t;
    const struct op_seq *seq = arg;
    TCB_t *pool = scheduler_get_task_pool();
    struct model m = { .owner = -1 };
    Mutex_t mx;
    uint32_t salt = seq->n ? seq->ops[0].arg / NTASKS : 0;
    scheduler_init();
    mutex_init(&mx);
    for (int i = 0; i < NTASKS; i++) {
        pool[i].priority = pool[i].base_priority = (uint8_t)((salt + (uint32_t)i * 3) % 7);
        pool[i].state = TASK_STATE_RUNNING;
        pool[i].next = NULL;
    }
    for (size_t k = 0; k < seq->n; k++) {
        int me = (int)(seq->ops[k].arg % NTASKS);
        bool lock = seq->ops[k].kind == 0;
        if (pool[me].state == TASK_STATE_BLOCKED || (lock ? m.owner == me : m.owner != me))
            continue;
        host_run(&pool[me]);
        if (lock) {
            mutex_lock(&mx);
            if (m.owner < 0)
                m.owner = me;
            else
                m.fifo[m.nwait++] = me;
        } else {
            mutex_unlock(&mx);
            m.owner = m.nwait ? m.fifo[0] : -1;
            for (int i = 1; i < m.nwait; i++)
                m.fifo[i - 1] = m.fifo[i];
            m.nwait -= m.nwait > 0;
        }
        PROP_CHECK(agrees(&m, &mx, pool));
    }
    return THEFT_TRIAL_PASS;
}

int main(void) {
    struct op_shape shape = { .len_bits = 7, .kind_bits = 1, .arg_bits = 8 };
    return prop_check("mutex owner runs at its best waiter's priority",
                      prop_mutex_matches_model, &shape, 500);
}
