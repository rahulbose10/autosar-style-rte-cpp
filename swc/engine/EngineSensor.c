/* EngineSensor: pretends to sample engine speed and sends it through the RTE. */
#include "Rte_EngineSensor.h"

static uint16 next_speed = 800u;

void EngineSensor_SampleSpeed(void)
{
    (void)Rte_Write_SpeedOut_EngineSpeed(next_speed);
    next_speed = (uint16)(next_speed + 100u);
}
