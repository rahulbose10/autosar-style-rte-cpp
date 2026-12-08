/* EngineMonitor: reads the latest engine speed through the RTE and prints it. */
#include <stdio.h>

#include "Rte_EngineMonitor.h"

void EngineMonitor_CheckSpeed(void)
{
    uint16 speed = 0u;
    if (Rte_Read_SpeedIn_EngineSpeed(&speed) == RTE_E_OK) {
        printf("EngineMonitor: EngineSpeed = %u\n", (unsigned)speed);
    }
}
