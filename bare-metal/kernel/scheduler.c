#include "scheduler.h"

typedef struct {
    TCB_t *head;
    TCB_t *tail;
} ReadyQueue_t;

static ReadyQueue_t ready_queues[MAX_PRIORITIES];
static TCB_t task_pool[MAX_TASKS];
static uint32_t next_task_id;
static uint32_t tick_count;

TCB_t *current_tcb;

void scheduler_init(void) {
    for (int i = 0; i < MAX_PRIORITIES; i++) {
        ready_queues[i].head = NULL;
        ready_queues[i].tail = NULL;
    }
    for (int i = 0; i < MAX_TASKS; i++) {
        task_pool[i].state = TASK_STATE_DEAD;
        task_pool[i].next = NULL;
    }
    current_tcb = NULL;
    next_task_id = 0;
    tick_count = 0;
}

static void enqueue_ready(TCB_t *tcb) {
    uint8_t p = tcb->priority;
    tcb->next = NULL;
    if (ready_queues[p].tail != NULL) {
        ready_queues[p].tail->next = tcb;
    } else {
        ready_queues[p].head = tcb;
    }
    ready_queues[p].tail = tcb;
}

static TCB_t *dequeue_ready(uint8_t priority) {
    ReadyQueue_t *q = &ready_queues[priority];
    if (q->head == NULL)
        return NULL;
    TCB_t *tcb = q->head;
    q->head = tcb->next;
    if (q->head == NULL)
        q->tail = NULL;
    tcb->next = NULL;
    return tcb;
}

TCB_t *scheduler_alloc_task(void) {
    for (int i = 0; i < MAX_TASKS; i++) {
        if (task_pool[i].state == TASK_STATE_DEAD) {
            task_pool[i].task_id = next_task_id++;
            return &task_pool[i];
        }
    }
    return NULL;
}

void scheduler_add_task(TCB_t *tcb) {
    tcb->state = TASK_STATE_READY;
    tcb->time_slice = DEFAULT_TIME_SLICE;
    enqueue_ready(tcb);
}

void scheduler_remove_task(TCB_t *tcb) {
    uint8_t p = tcb->priority;
    ReadyQueue_t *q = &ready_queues[p];

    if (q->head == NULL)
        return;

    if (q->head == tcb) {
        q->head = tcb->next;
        if (q->head == NULL)
            q->tail = NULL;
        tcb->next = NULL;
        return;
    }

    TCB_t *prev = q->head;
    while (prev->next && prev->next != tcb)
        prev = prev->next;

    if (prev->next == tcb) {
        prev->next = tcb->next;
        if (q->tail == tcb)
            q->tail = prev;
        tcb->next = NULL;
    }
}

/* True when a ready task has a higher priority than the running one. */
bool scheduler_higher_ready(void) {
    if (!current_tcb)
        return false;
    for (int p = 0; p < current_tcb->priority; p++)
        if (ready_queues[p].head != NULL)
            return true;
    return false;
}

/* Put the running task back in the ready queue if a higher one is ready */
void scheduler_preempt(void) {
    if (current_tcb && current_tcb->state == TASK_STATE_RUNNING && scheduler_higher_ready()) {
        current_tcb->state = TASK_STATE_READY;
        enqueue_ready(current_tcb);
    }
}

void scheduler_set_priority(TCB_t *tcb, uint8_t priority) {
    if (tcb->state == TASK_STATE_READY) {
        scheduler_remove_task(tcb);
        tcb->priority = priority;
        enqueue_ready(tcb);
    } else {
        tcb->priority = priority;
    }
}

TCB_t *scheduler_select_next(void) {
    for (int p = 0; p < MAX_PRIORITIES; p++) {
        TCB_t *next = dequeue_ready((uint8_t)p);
        if (next != NULL) {
            next->state = TASK_STATE_RUNNING;
            next->time_slice = DEFAULT_TIME_SLICE;
            current_tcb = next;
            return next;
        }
    }
    /* No ready task; cannot happen once kernel_start has added the idle task */
    return current_tcb;
}

uint32_t scheduler_ticks(void) {
    return tick_count;
}

/* Advance *wake by period; return the ticks left until it, 0 if passed. */
uint32_t scheduler_delay_until(uint32_t *wake, uint32_t period) {
    *wake += period;
    int32_t left = (int32_t)(*wake - tick_count);
    return left > 0 ? (uint32_t)left : 0;
}

void scheduler_tick(void) {
    tick_count++;

    /* Decrement sleeping tasks and wake them if ready */
    for (int i = 0; i < MAX_TASKS; i++) {
        if (task_pool[i].state == TASK_STATE_SLEEPING) {
            if (task_pool[i].delay_ticks > 0)
                task_pool[i].delay_ticks--;
            if (task_pool[i].delay_ticks == 0) {
                task_pool[i].state = TASK_STATE_READY;
                enqueue_ready(&task_pool[i]);
            }
        }
    }

    /* Preempt the current task when its slice ends or a higher priority woke */
    if (current_tcb && current_tcb->state == TASK_STATE_RUNNING) {
        if (current_tcb->time_slice > 0)
            current_tcb->time_slice--;
        if (current_tcb->time_slice == 0 || scheduler_higher_ready()) {
            current_tcb->state = TASK_STATE_READY;
            enqueue_ready(current_tcb);
        }
    }
}

/* Expose task pool for testing and kernel use */
TCB_t *scheduler_get_task_pool(void) {
    return task_pool;
}
