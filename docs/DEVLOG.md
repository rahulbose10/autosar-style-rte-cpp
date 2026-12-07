## SETUP (2026-08-31)

- Installed the toolchain: build-essential, cmake, git, g++, libpugixml-dev, graphviz, clang-format.
- Wrote the top-level CMakeLists.txt. C++17 is enforced, and GoogleTest is pulled in via
  FetchContent, pinned to v1.14.0 so the build stays reproducible.
- Sanity test suite passes, 2/2. One test just confirms the toolchain links at all, the other
  confirms std::variant works, since BUILD 1's PortInterface depends on it.
- Repo skeleton created across the 13 AUTOSAR-layer folders (model, parser, generator, rte, os,
  bsw, swc, and so on).

## August 2026: setup

- VM A: Ubuntu 22.04 in VirtualBox, GCC 11.4.0, CMake, pugixml, graphviz.
- C++17 CMake project, out-of-source build, GoogleTest v1.14.0 pinned through FetchContent.
- 2/2 sanity tests passing. Repo pushed to GitHub, branch renamed to main.

## 2026-12-08: BUILD 1, metamodel and model dump

### Built

- `model/metamodel.h`, header-only, committed in eight steps: strong ids,
  data types and init values, sender-receiver and client-server interfaces,
  ports and access points, runnables and RTE events, component types and
  connectors, the OS mapping, and `SystemModel`.
- `model/model_dump.cpp`: prints the whole model as indented text. References
  print as ids, so a broken model still dumps.
- `tests/sample_models.h`: the Engine example built in code. EngineSensor
  sends EngineSpeed every 10 ms, EngineMonitor runs when it arrives. One task,
  one alarm, one mapping entry per event.
- `tests/test_metamodel.cpp`: well-formedness checks (port interfaces, event
  runnables, access point targets, mapping entries), a test that breaks three
  references in a copy and expects exactly three problems, and dump tests.
- `docs/simplifications.md`: init value on the data element, flat structs,
  "can enter" exclusive areas only, one instance per component type, alarms
  in milliseconds.

### Decisions

- Every object is referred to by a typed id, never a pointer. Id 0 means
  "no object". Ids are unique across the whole model.
- Components own their ports, runnables, events and exclusive areas by value,
  mirroring ARXML nesting. Copying a SystemModel gives an independent copy.
- Tasks have no period. The alarm that activates a task carries the cycle.
- Events have their own ids because the mapping places events, not runnables.
- Stayed on C++17. Nothing so far needs C++20, and GCC 11.4 has no std::format.

### What broke

- `git push` failed with 403. The saved credential could authenticate but had
  no write access to this repo. Cleared it with `git credential reject` and
  pushed with a new token that has Contents read and write.
- Compiling the header directly with `-x c++ -fsyntax-only` warned
  `#pragma once in main file`. The header was fine; checking it through a
  small .cpp that includes it is the correct test.

### Output

Compile-time checks that must fail:

    error: could not convert 'r' from 'Id<rte::model::RunnableTag>' to 'Id<rte::model::PortTag>'
    error: no match for 'operator==' (operand types are 'const PortId' ... and 'rte::model::Id<rte::model::RunnableTag>')
    error: 'struct rte::model::Task' has no member named 'period_ms'

ctest:

    100% tests passed, 0 tests failed out of 7

### Learned

- Typed ids pay off early. Passing a RunnableId where a PortId was expected
  failed to compile, and the same protection worked inside the find_by_id
  template without any extra code.
- Ids instead of pointers make copies safe. A copied SystemModel could be
  broken on purpose without touching the original, which is what the
  validator tests in BUILD 3 will rely on.
- std::uint8_t is an unsigned char, so streaming it prints a character, not a
  number. Error codes in the dump are cast to unsigned first.
- 0.01 * 1000.0 is not guaranteed to be exactly 10 in floating point, so
  converting a TimingEvent period to milliseconds needs rounding, not a cast.
- A switch that lists every enum value with no default lets -Wall point at
  every switch that misses a newly added value.

### Next

BUILD 2: parse examples/engine.arxml with pugixml. The parsed model must dump
exactly like the hand-built one.
