/* The task and alarm tables the generator writes into Rte.c, and the two
   functions that connect a generated RTE to the OS. */
#ifndef RTE_OSCONFIG_H
#define RTE_OSCONFIG_H

#include "Rte.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*Rte_TaskBodyType)(void);

typedef struct {
    const char* name;
    uint32 priority;       /* higher number = higher priority */
    boolean extended;      /* TRUE for an extended task */
    Rte_TaskBodyType body; /* the generated task body */
} Rte_TaskConfigType;

typedef struct {
    const char* name;
    uint32 task;      /* index into Rte_TaskConfig */
    uint32 offset_ms;
    uint32 cycle_ms;  /* 0 means once */
} Rte_AlarmConfigType;

/* Generated in Rte.c. C has no empty arrays, so an empty table still has one
   unused entry, and its count is 0. */
extern const Rte_TaskConfigType Rte_TaskConfig[];
extern const uint32 Rte_TaskCount;
extern const Rte_AlarmConfigType Rte_AlarmConfig[];
extern const uint32 Rte_AlarmCount;

/* Generated in Rte.c. StartOS calls it once: it activates the task of every
   InitEvent. */
void Rte_Start(void);

/* Provided by the OS side: ActivateTask for the task with this index. */
void Rte_ActivateTask(uint32 task);

#ifdef __cplusplus
}
#endif

#endif /* RTE_OSCONFIG_H */
