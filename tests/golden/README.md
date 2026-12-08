# Golden files

Expected generator output. tests/test_generator.cpp regenerates the RTE and
compares it with these files byte for byte. clang-format is never run on
generated code, so the comparison does not depend on a formatter version.

To accept an intended change:

1. Run `cmake --build build`. This regenerates build/generated/engine.
2. Run `diff -u tests/golden/engine build/generated/engine` and read every
   changed line.
3. Only if every change is intended, run
   `cp build/generated/engine/* tests/golden/engine/`.
