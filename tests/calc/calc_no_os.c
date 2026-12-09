/* The client-server test calls the client runnable directly and has no OS,
   so activating a task does nothing here. */
#include "Rte_OsConfig.h"

void Rte_ActivateTask(uint32 task)
{
    (void)task;
}
