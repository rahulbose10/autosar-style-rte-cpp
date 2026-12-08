/* Engine demo. Until the OS layer exists, this main calls the runnables
   directly, in a fixed order. Later builds replace it with generated task
   bodies run by the scheduler. */
#include "Rte_EngineMonitor.h"
#include "Rte_EngineSensor.h"

int main(void)
{
    int i;

    EngineMonitor_CheckSpeed(); /* nothing written yet: prints the init value */
    for (i = 0; i < 3; ++i) {
        EngineSensor_SampleSpeed();
        EngineMonitor_CheckSpeed();
    }
    return 0;
}
