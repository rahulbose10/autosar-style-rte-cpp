/* The BUILD 5 client-server test: a client calls a server operation and
   gets a value back, and an application error passes through untouched. */
#include <stdio.h>

#include "Rte_Client.h"

extern sint32 Client_sum;
extern Std_ReturnType Client_sum_status;
extern sint32 Client_overflow_result;
extern Std_ReturnType Client_overflow_status;

int main(void)
{
    int ok;

    Client_UseCalc();

    printf("Add(2, 3) returned %u, result %ld\n", (unsigned)Client_sum_status, (long)Client_sum);
    printf("Add(INT32_MAX, 1) returned %u, result %ld\n", (unsigned)Client_overflow_status,
           (long)Client_overflow_result);

    ok = Client_sum_status == RTE_E_OK && Client_sum == 5 &&
         Client_overflow_status == RTE_E_CalcInterface_E_OVERFLOW &&
         Client_overflow_result == -1;
    printf(ok ? "client-server test passed\n" : "client-server test failed\n");
    return ok ? 0 : 1;
}
