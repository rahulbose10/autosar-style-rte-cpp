/* Client: calls Add twice, once normally and once so that it overflows. */
#include "Rte_Client.h"

sint32 Client_sum = 0;
Std_ReturnType Client_sum_status = 0xFFu;
sint32 Client_overflow_result = -1;
Std_ReturnType Client_overflow_status = 0xFFu;

void Client_UseCalc(void)
{
    Client_sum_status = Rte_Call_Calc_Add(2, 3, &Client_sum);
    Client_overflow_status = Rte_Call_Calc_Add(INT32_MAX, 1, &Client_overflow_result);
}
