# Simplifications

This project is AUTOSAR-inspired, not AUTOSAR-compliant. These are the places
where it deliberately differs from the standard, and why.

## Init value lives on the data element

In AUTOSAR the init value of a sender-receiver data element is set on the
port's communication spec (ComSpec), so two receivers of the same data can
start from different values. Here it is stored once on the data element.
Every receiver starts from the same value. This keeps the model and the
generator simpler, and no example in this project needs per-port init values.

## Flat structs only

Struct types contain primitive fields only: no nested structs, no arrays.
One flat struct is enough to show torn reads and how exclusive areas fix them.

## Exclusive areas: "can enter" only

AUTOSAR lets a runnable use an exclusive area in two ways. With "can enter",
the runnable calls Rte_Enter and Rte_Exit itself around the critical code.
With "runs inside", the RTE holds the lock for the whole runnable. Only
"can enter" is modelled here. It is the one that makes the locking visible in
the code, which is the point of the torn read demo.

## One instance per component type

In AUTOSAR a component type is a blueprint, and the system contains
prototypes (instances) of it. Connectors and ECU mapping refer to those
instances, so the same type can appear twice, for example a left and a right
wheel speed sensor. Here every component type exists exactly once, so
connectors and the mapping refer to component types directly. No example in
this project needs two instances of the same type.

## Alarms count milliseconds, not counter ticks

In AUTOSAR OS an alarm is attached to a counter and its cycle and offset are
counted in that counter's ticks. Here there is one implicit 1 ms counter, so
alarms store their cycle and offset directly in milliseconds. Every period in
this project is a whole number of milliseconds, so nothing is lost.

## The mapping input is a project format

Real AUTOSAR keeps the placement of components on ECUs in the system
description, and the mapping of RTE events to OS tasks in the ECU
configuration. Both are verbose. This project puts ECUs, tasks, alarms,
resources and event-to-task entries into one small XML file of its own
(examples/*_mapping.xml). That file is not an AUTOSAR format. It refers to
ARXML elements by their AUTOSAR paths, so a renamed element is caught.

## ARXML subset

Only a subset of ARXML elements is read, and files are not validated against
the official XSD. Data types are the AUTOSAR platform types, referenced as
/AUTOSAR_Platform/ImplementationDataTypes/<name>, and are built into the
parser instead of being read from a file.

The init value of a data element is written where AUTOSAR puts it, in the
receiver's communication spec. The parser copies it onto the data element
(see "Init value lives on the data element" above), so every receiver of the
same data element must give the same init value.

## Generated RTE code

- Platform types and Std_ReturnType live in one hand-written file,
  rte/Std_Types.h, instead of Platform_Types.h and Std_Types.h.
- No compiler abstraction macros (FUNC, P2VAR) and no memory mapping
  sections. Generated functions use plain C declarations.
- Rte_Read always returns RTE_E_OK. A port with no connector reads its init
  value. A real RTE has more return codes for such cases.

## Queued data

- When several receivers are connected, Rte_Send pushes to every queue and
  returns RTE_E_LIMIT if any of them was full. The other receivers still get
  the value.
- Queues are not protected against concurrent access yet. Everything runs on
  one thread until the OS layer exists.

## Client-server calls

- Rte_Call is always a synchronous direct call into the server runnable, in
  the caller's task. A server whose OperationInvokedEvent is mapped to a task
  is rejected by the generator.
- An unconnected client port is rejected by the generator instead of
  returning an "unconnected" code at runtime.
- Arguments must be primitive types.

## Scheduler

- Preemption is modelled, not real. The OS runs in one thread on virtual
  ticks. A task's execution time is written as Work steps, and a higher-
  priority task can take over only between ticks or between steps, never in
  the middle of a step. Real preemption would need real-time threads under
  SCHED_FIFO, which on VM A means lifting `ulimit -r 0` and pinning every
  task thread to one of the 4 CPUs.
- One CPU is modelled.
- A basic task allows one activation at a time. Extra activations are lost
  and counted, not queued.
- Resources use OSEK's immediate priority ceiling. Turning the ceiling off
  makes them plain locks, which exists only for the priority inversion test.

## Task bodies and RTE events

- A data received or init event is a pending flag in the generated RTE. The
  task body runs the runnable only when its flag is set, then clears it.
- A write activates the receiving event's task only when that task does not
  already run a runnable that writes the data. Otherwise the task picks the
  event up by itself, in the same activation if the event comes later in the
  body, or in the next one.
- A timing event's runnable runs on every activation of its task, also when
  the task was activated for a data received or init event. Keep timing and
  data events in separate tasks when that matters.
- An event can be mapped to only one task.
- Runnables take no simulated time. Each task body is one step for the OS.
