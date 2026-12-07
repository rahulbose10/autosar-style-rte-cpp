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
