/* TwinA for the same-names fixture. Its code uses the same short names as
   TwinB: Rte_Read_In_Value and Rte_Write_Out_Value. */
#include "Rte_TwinA.h"

uint8 TwinA_last_read = 0u;

void TwinA_Step(void)
{
    (void)Rte_Read_In_Value(&TwinA_last_read);
    (void)Rte_Write_Out_Value(10u);
}
