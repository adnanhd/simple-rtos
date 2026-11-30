#include "prop.h"
#include "semaphore.h"
#include "scheduler.h"

/* Host stubs; the stub yield only counts, the task stays where it is */
uint32_t irq_disable(void) { return 0; }
void irq_restore(uint32_t flags) { (void)flags; }
static int yield_calls;
void task_yield(void) { yield_calls++; }

#define NTASKS 6

struct model {
    int count;
    int fifo[NTASKS];       /* blocked tasks, oldest first */
    int nwait;
    bool ready[NTASKS];     /* woken, waiting in a ready queue */
};

static bool model_higher_ready(const struct model *m, const TCB_t *pool, int me) {
    for (int i = 0; i < NTASKS; i++)
        if (m->ready[i] && pool[i].priority < pool[me].priority)
            return true;
    return false;
}

static bool agrees(const struct model *m, const Semaphore_t *sem, TCB_t *pool) {
    if (sem->count != m->count)
        return false;
    const TCB_t *w = sem->waiting;
    for (int i = 0; i < m->nwait; i++, w = w->next)
        if (w != &pool[m->fifo[i]] || w->state != TASK_STATE_BLOCKED)
            return false;
    if (w != NULL)
        return false;
    for (int i = 0; i < NTASKS; i++)
        if (m->ready[i] != (pool[i].state == TASK_STATE_READY))
            return false;
    return true;
}

/* Run as task `me`: the scheduler picked it, so it leaves its ready queue */
static void run_as(struct model *m, TCB_t *pool, int me) {
    if (m->ready[me])
        scheduler_remove_task(&pool[me]);
    m->ready[me] = false;
    pool[me].state = TASK_STATE_RUNNING;
    current_tcb = &pool[me];
}

/* ops: kind 0 wait, kind 1 signal, by task arg % NTASKS; arg / NTASKS of
 * the first op sets the initial count. Priorities are 0..3 by index. */
static enum theft_trial_res prop_semaphore_matches_model(struct theft *t, void *arg) {
    (void)t;
    const struct op_seq *seq = arg;
    TCB_t *pool = scheduler_get_task_pool();
    struct model m = { .count = seq->n ? (int)(seq->ops[0].arg / NTASKS % 4) : 0 };
    Semaphore_t sem;
    scheduler_init();
    for (int i = 0; i < NTASKS; i++) {
        pool[i].priority = (uint8_t)(i % 4);
        pool[i].state = TASK_STATE_RUNNING;
        pool[i].next = NULL;
    }
    semaphore_init(&sem, m.count);
    yield_calls = 0;

    for (size_t k = 0; k < seq->n; k++) {
        int me = (int)(seq->ops[k].arg % NTASKS);
        if (pool[me].state == TASK_STATE_BLOCKED)
            continue;
        run_as(&m, pool, me);
        int yields = yield_calls;
        bool expect_yield;
        if (seq->ops[k].kind == 0) {
            semaphore_wait(&sem);
            expect_yield = --m.count < 0;
            if (expect_yield)
                m.fifo[m.nwait++] = me;
        } else {
            semaphore_signal(&sem);
            m.count++;
            expect_yield = false;
            if (m.nwait > 0) {
                m.ready[m.fifo[0]] = true;
                for (int i = 1; i < m.nwait; i++)
                    m.fifo[i - 1] = m.fifo[i];
                m.nwait--;
                expect_yield = model_higher_ready(&m, pool, me);
            }
        }
        PROP_CHECK((yield_calls - yields) == (expect_yield ? 1 : 0));
        PROP_CHECK(agrees(&m, &sem, pool));
        PROP_CHECK(m.count >= 0 || -m.count == m.nwait);
    }
    return THEFT_TRIAL_PASS;
}

int main(void) {
    struct op_shape shape = { .len_bits = 7, .kind_bits = 1, .arg_bits = 6 };
    return prop_check("semaphore matches a counter plus FIFO model",
                      prop_semaphore_matches_model, &shape, 500);
}
