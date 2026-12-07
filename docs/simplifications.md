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
