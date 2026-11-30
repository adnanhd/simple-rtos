#include "ipc.h"
#include "mem.h"
#include "scheduler.h"
#include "irq.h"

/* Weak symbol - overridden by real implementation on bare-metal */
__attribute__((weak)) void task_yield(void) { }

/* Block the current task at the tail of a wait list; IRQs must be off. */
static void block_on(TCB_t **list) {
    while (*list)
        list = &(*list)->next;
    current_tcb->state = TASK_STATE_BLOCKED;
    current_tcb->next = NULL;
    *list = current_tcb;
    task_yield();
}

/* Make the oldest waiter ready and yield if it outranks us; IRQs must be off. */
static void wake_one(TCB_t **list) {
    TCB_t *task = *list;
    if (!task)
        return;
    *list = task->next;
    task->next = NULL;
    scheduler_add_task(task);
    if (scheduler_higher_ready())
        task_yield();
}

int ipc_init(IPC_t *q, size_t capacity) {
    q->buffer = (void **)my_malloc(capacity * sizeof(void *));
    if (!q->buffer)
        return -1;
    q->capacity = capacity;
    q->head = 0;
    q->tail = 0;
    q->count = 0;
    q->waitingConsumers = NULL;
    q->waitingProducers = NULL;
    return 0;
}

void ipc_destroy(IPC_t *q) {
    my_free(q->buffer);
    q->buffer = NULL;
}

int ipc_send(IPC_t *q, void *message) {
    uint32_t flags = irq_disable();
    /* Re-check after waking: another producer may have taken the slot */
    while (q->count == q->capacity)
        block_on(&q->waitingProducers);
    q->buffer[q->tail] = message;
    q->tail = (q->tail + 1) % q->capacity;
    q->count++;
    wake_one(&q->waitingConsumers);
    irq_restore(flags);
    return 0;
}

int ipc_receive(IPC_t *q, void **message) {
    uint32_t flags = irq_disable();
    /* Re-check after waking: another consumer may have taken the message */
    while (q->count == 0)
        block_on(&q->waitingConsumers);
    *message = q->buffer[q->head];
    q->head = (q->head + 1) % q->capacity;
    q->count--;
    wake_one(&q->waitingProducers);
    irq_restore(flags);
    return 0;
}
