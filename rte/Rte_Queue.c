#include "Rte_Queue.h"

#include <string.h>

Std_ReturnType Rte_QueuePush(Rte_QueueType* queue, const void* element)
{
    uint16 tail;

    if (queue->count >= queue->capacity) {
        queue->lost = TRUE;
        return RTE_E_LIMIT;
    }
    tail = (uint16)((queue->head + queue->count) % queue->capacity);
    memcpy(&queue->storage[(uint32)tail * queue->element_size], element, queue->element_size);
    queue->count++;
    return RTE_E_OK;
}

Std_ReturnType Rte_QueuePop(Rte_QueueType* queue, void* element)
{
    Std_ReturnType result;

    if (queue->count == 0u) {
        return RTE_E_NO_DATA;
    }
    memcpy(element, &queue->storage[(uint32)queue->head * queue->element_size],
           queue->element_size);
    queue->head = (uint16)((queue->head + 1u) % queue->capacity);
    queue->count--;

    result = (queue->lost == TRUE) ? RTE_E_LOST_DATA : RTE_E_OK;
    queue->lost = FALSE;
    return result;
}
