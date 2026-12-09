/* The BUILD 5 queue test, exactly as specified: queue length 8, nine sends,
   then receives until the queue is empty. It calls the RTE API directly, the
   way Keypad and Display would. */
#include <stdio.h>

#include "Rte_Display.h"
#include "Rte_Keypad.h"

static int failures = 0;

static void expect(int ok, const char* what)
{
    if (!ok) {
        printf("FAIL: %s\n", what);
        failures++;
    }
}

int main(void)
{
    uint8 i;
    uint8 value = 0u;
    Std_ReturnType result;

    for (i = 1u; i <= 8u; ++i) {
        expect(Rte_Send_KeyOut_KeyPress(i) == RTE_E_OK, "sends 1 to 8 return RTE_E_OK");
    }
    expect(Rte_Send_KeyOut_KeyPress(9u) == RTE_E_LIMIT, "send 9 returns RTE_E_LIMIT");

    result = Rte_Receive_KeyIn_KeyPress(&value);
    expect(value == 1u, "receive 1 returns value 1");
    expect((result & RTE_E_LOST_DATA) != 0u, "receive 1 has the RTE_E_LOST_DATA bit set");

    for (i = 2u; i <= 8u; ++i) {
        result = Rte_Receive_KeyIn_KeyPress(&value);
        expect(result == RTE_E_OK && value == i,
               "receives 2 to 8 return values 2 to 8 with RTE_E_OK");
    }

    expect(Rte_Receive_KeyIn_KeyPress(&value) == RTE_E_NO_DATA,
           "receive 9 returns RTE_E_NO_DATA");

    printf(failures == 0 ? "queue test passed\n" : "queue test failed\n");
    return failures == 0 ? 0 : 1;
}
