#include "prop.h"
#include "scheduler.h"

/* Reference scheduler: one FIFO array per priority, tasks by pool index */
struct model {
    int queue[MAX_PRIORITIES][MAX_TASKS];
    int len[MAX_PRIORITIES];
    TaskState_t state[MAX_TASKS];
    uint32_t delay[MAX_TASKS];
    uint8_t prio[MAX_TASKS];
    int ntasks;
    int current;            /* -1: none */
    uint32_t slice;         /* of the current task */
};

static void model_enqueue(struct model *m, int i) {
    m->state[i] = TASK_STATE_READY;
    m->queue[m->prio[i]][m->len[m->prio[i]]++] = i;
}

static bool model_higher_ready(const struct model *m) {
    if (m->current < 0)
        return false;
    for (int p = 0; p < m->prio[m->current]; p++)
        if (m->len[p])
            return true;
    return false;
}

static void model_select(struct model *m) {
    for (int p = 0; p < MAX_PRIORITIES; p++) {
        if (m->len[p]) {
            int i = m->queue[p][0];
            for (int j = 1; j < m->len[p]; j++)
                m->queue[p][j - 1] = m->queue[p][j];
            m->len[p]--;
            m->state[i] = TASK_STATE_RUNNING;
            m->slice = DEFAULT_TIME_SLICE;
            m->current = i;
            return;
        }
    }
}

static bool model_running(const struct model *m) {
    return m->current >= 0 && m->state[m->current] == TASK_STATE_RUNNING;
}

/* Timer tick as irq_dispatch drives it: tick, then switch if preempted */
static void model_tick(struct model *m) {
    for (int i = 0; i < m->ntasks; i++) {
        if (m->state[i] != TASK_STATE_SLEEPING)
            continue;
        if (m->delay[i] > 0)
            m->delay[i]--;
        if (m->delay[i] == 0)
            model_enqueue(m, i);
    }
    if (model_running(m)) {
        if (m->slice > 0)
            m->slice--;
        if (m->slice == 0 || model_higher_ready(m))
            model_enqueue(m, m->current);
    }
    if (m->current >= 0 && !model_running(m))
        model_select(m);
}

static void real_tick(void) {
    scheduler_tick();
    if (current_tcb && current_tcb->state != TASK_STATE_RUNNING)
        scheduler_select_next();
}

static int nth_blocked(const struct model *m, uint32_t n) {
    int count = 0;
    for (int i = 0; i < m->ntasks; i++)
        count += m->state[i] == TASK_STATE_BLOCKED;
    if (count == 0)
        return -1;
    n %= (uint32_t)count;
    for (int i = 0; i < m->ntasks; i++)
        if (m->state[i] == TASK_STATE_BLOCKED && n-- == 0)
            return i;
    return -1;
}

static bool agrees(const struct model *m, TCB_t *pool) {
    if (current_tcb != (m->current < 0 ? NULL : &pool[m->current]))
        return false;
    if (model_running(m) && current_tcb->time_slice != m->slice)
        return false;
    if (scheduler_higher_ready() != model_higher_ready(m))
        return false;
    for (int i = 0; i < m->ntasks; i++) {
        if (pool[i].state != m->state[i])
            return false;
        if (m->state[i] == TASK_STATE_SLEEPING && pool[i].delay_ticks != m->delay[i])
            return false;
    }
    return true;
}

/* Apply one op to both the scheduler and the model */
static void apply(struct model *m, TCB_t *pool, const struct op *op) {
    TCB_t *cur = current_tcb;
    switch (op->kind) {
    case 0: {   /* create a task at priority arg */
        if (m->ntasks == MAX_TASKS)
            break;
        TCB_t *tcb = scheduler_alloc_task();
        tcb->priority = (uint8_t)(op->arg % MAX_PRIORITIES);
        tcb->delay_ticks = 0;
        scheduler_add_task(tcb);
        m->prio[m->ntasks] = tcb->priority;
        model_enqueue(m, m->ntasks++);
        break;
    }
    case 1:     /* yield */
        if (cur && cur->state == TASK_STATE_RUNNING)
            scheduler_add_task(cur);
        scheduler_select_next();
        if (model_running(m))
            model_enqueue(m, m->current);
        model_select(m);
        break;
    case 2:     /* block the running task */
    case 3:     /* sleep the running task for arg % 5 ticks */
        if (!model_running(m))
            break;
        cur->state = op->kind == 2 ? TASK_STATE_BLOCKED : TASK_STATE_SLEEPING;
        cur->delay_ticks = op->arg % 5;
        m->state[m->current] = cur->state;
        m->delay[m->current] = cur->delay_ticks;
        scheduler_select_next();
        model_select(m);
        break;
    case 4: {   /* wake the arg-th blocked task */
        int i = nth_blocked(m, op->arg);
        if (i < 0)
            break;
        scheduler_add_task(&pool[i]);
        model_enqueue(m, i);
        break;
    }
    default:    /* timer tick */
        real_tick();
        model_tick(m);
        break;
    }
}

static enum theft_trial_res prop_scheduler_matches_model(struct theft *t, void *arg) {
    (void)t;
    const struct op_seq *seq = arg;
    TCB_t *pool = scheduler_get_task_pool();
    struct model m = { .current = -1 };
    scheduler_init();

    for (size_t k = 0; k < seq->n; k++) {
        apply(&m, pool, &seq->ops[k]);
        PROP_CHECK(agrees(&m, pool));
    }
    /* Drain: block whatever runs and compare the order tasks come out */
    while (m.current >= 0) {
        int before = m.current;
        current_tcb->state = TASK_STATE_BLOCKED;
        m.state[m.current] = TASK_STATE_BLOCKED;
        scheduler_select_next();
        model_select(&m);
        PROP_CHECK(agrees(&m, pool));
        if (m.current == before)
            break;
    }
    return THEFT_TRIAL_PASS;
}

int main(void) {
    /* kinds 5-7 are ticks, so sleepers wake and slices run out */
    struct op_shape shape = { .len_bits = 8, .kind_bits = 3, .arg_bits = 4 };
    return prop_check("scheduler matches a per-priority FIFO model",
                      prop_scheduler_matches_model, &shape, 500);
}
