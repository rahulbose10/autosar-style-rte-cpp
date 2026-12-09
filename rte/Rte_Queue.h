/* A fixed-capacity FIFO queue for queued sender-receiver data. The generator
   creates one per receiving port and queued data element, with static
   storage sized from QUEUE-LENGTH, so nothing is allocated at runtime.
   Not protected against concurrent access: callers must not push and pop
   from different threads at the same time. */
#ifndef RTE_QUEUE_H
#define RTE_QUEUE_H

#include "Rte.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8* storage;      /* capacity * element_size bytes */
    uint16 element_size; /* bytes per element */
    uint16 capacity;     /* QUEUE-LENGTH */
    uint16 head;         /* index of the oldest element */
    uint16 count;        /* elements currently stored */
    boolean lost;        /* a push failed since the last successful pop */
} Rte_QueueType;

/* Adds a copy of *element at the back. RTE_E_LIMIT if the queue is full:
   the element is dropped and the queue remembers that data was lost. */
Std_ReturnType Rte_QueuePush(Rte_QueueType* queue, const void* element);

/* Copies the oldest element into *element and removes it. RTE_E_NO_DATA if
   the queue is empty. RTE_E_LOST_DATA if data was lost since the last
   successful pop; that flag is then cleared. */
Std_ReturnType Rte_QueuePop(Rte_QueueType* queue, void* element);

#ifdef __cplusplus
}
#endif

#endif /* RTE_QUEUE_H */
