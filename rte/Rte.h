/* Common RTE definitions, included by every generated header.
   RTE_E_LOST_DATA is an overlay bit: it is combined with another code, so
   test it with a mask, for example (result & RTE_E_LOST_DATA) != 0. */
#ifndef RTE_H
#define RTE_H

#include "Std_Types.h"

#define RTE_E_OK        ((Std_ReturnType)0u)
#define RTE_E_LOST_DATA ((Std_ReturnType)64u)
#define RTE_E_LIMIT     ((Std_ReturnType)130u)
#define RTE_E_NO_DATA   ((Std_ReturnType)131u)

#endif /* RTE_H */
