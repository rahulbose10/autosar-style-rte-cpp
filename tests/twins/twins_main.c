/* Runs both twins and checks that each write reached the other twin.
   This file cannot include both generated headers: they define the same
   short names. That is why a component only ever includes its own header. */
#include <stdio.h>

#include "Std_Types.h"

void TwinA_Step(void);
void TwinB_Step(void);
extern uint8 TwinA_last_read;
extern uint8 TwinB_last_read;

int main(void)
{
    TwinA_Step(); /* reads 0, writes 10 to TwinB */
    TwinB_Step(); /* reads 10, writes 20 to TwinA */
    TwinA_Step(); /* reads 20 */

    printf("TwinA read %u, TwinB read %u\n", (unsigned)TwinA_last_read,
           (unsigned)TwinB_last_read);
    return (TwinA_last_read == 20u && TwinB_last_read == 10u) ? 0 : 1;
}
