/* Calculator: serves Add. An overflow is reported as the application error
   E_OVERFLOW, and result is then left untouched. */
#include "Rte_Calculator.h"

Std_ReturnType Calculator_Add(sint32 a, sint32 b, sint32* result)
{
    if ((b > 0 && a > INT32_MAX - b) || (b < 0 && a < INT32_MIN - b)) {
        return RTE_E_CalcInterface_E_OVERFLOW;
    }
    *result = a + b;
    return RTE_E_OK;
}
