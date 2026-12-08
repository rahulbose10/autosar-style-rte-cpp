/* TwinB for the same-names fixture. Same short names as TwinA, different
   functions behind them. */
#include "Rte_TwinB.h"

uint8 TwinB_last_read = 0u;

void TwinB_Step(void)
{
    (void)Rte_Read_In_Value(&TwinB_last_read);
    (void)Rte_Write_Out_Value(20u);
}
