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

## 2026-12-09: BUILD 2, ARXML parser and mapping reader

### Built

- `examples/engine.arxml`: the Engine system in a subset of AUTOSAR 4.3 ARXML.
- `examples/engine_mapping.xml`: ECU, task, alarm, resource and event-to-task
  entries in a small project format (not AUTOSAR), referring to ARXML paths.
- `parser/xml_file`: loads a file into its own buffer with pugixml's
  load_buffer and turns byte offsets into line numbers by counting newlines.
  Errors read `file:line: message`.
- `parser/arxml_index`: pass 1. Every element with a SHORT-NAME gets its
  AUTOSAR path. Duplicate paths fail and name both lines.
- `parser/arxml_parser`: pass 2. Interfaces, components, ports, runnables,
  access points, events, exclusive areas and connectors. Every reference is
  checked for existence and for the right element kind.
- `parser/mapping_reader`: reads the mapping file and turns its paths into
  the ids the ARXML pass handed out.
- `tests/data/calc.arxml`: a client-server system for the parser tests.
- `rte_parser` library linked to `pugixml::pugixml`, found by `find_package`.

### Decisions

- Mapping input is a project XML file, labelled as not AUTOSAR in
  docs/simplifications.md. Same loader and line numbers as the ARXML.
- Ids are numbered per kind in file order, so the parsed ids match the
  hand-built model.
- Runnable ids are handed out before events are read, because events refer
  to runnables listed later in the file.
- Init values are read from the receiver com spec, where AUTOSAR puts them,
  and copied onto the data element. Two receivers with different init
  values are an error.
- Anything outside the supported subset is an error, never silently skipped.

### What broke

- Expected the missing-reference error on line 107. It was 108: the error
  points at the START-ON-EVENT-REF line, one below the event's SHORT-NAME.
  The tests now work out the expected line from the edited text instead of
  hard-coding it.

### Output

Pass 1 on engine.arxml: 21 paths. Error checks:

    /tmp/bad_tag.arxml:6: Start-end tags mismatch
    /tmp/dup.arxml:5: duplicate path /Twice, first defined at line 4
    /tmp/missing_ref.arxml:108: reference to missing path /SwComponentTypes/EngineMonitor/EngineMonitorBehavior/CheckSped
    /tmp/wrong_kind.arxml:41: /SwComponentTypes/EngineMonitor/SpeedIn is a <R-PORT-PROTOTYPE>, which is the wrong kind for <PROVIDED-INTERFACE-TREF>

ctest:

    100% tests passed, 0 tests failed out of 12

### Learned

- ARXML refers to things defined further down the file, so one pass cannot
  resolve references. Pass 1 indexes every path, pass 2 resolves them.
- pugixml gives byte offsets, not lines. Keeping the file text and counting
  newlines before the offset gives the line.
- Comparing two `const char*` with `!=` compares addresses, not text. One
  side has to be a `std::string`.
- `strtoull` turns "-1" into a huge positive number instead of failing, so
  the parser rejects a minus sign itself.
- Targets created by `find_package` are only visible in that directory and
  below it, so `find_package(pugixml)` sits in the root CMakeLists.txt.

### Open

- Some wrapper element names used in the ARXML files are not yet checked
  against the AUTOSAR 4.3.0 XSD, including SW-DATA-DEF-PROPS, the IREF
  elements, NUMERICAL-VALUE-SPECIFICATION and the client-server error
  elements.

### Next

BUILD 3: the validator, with each rule tested on a broken copy of a good
model.

## 2026-12-09: BUILD 3, validator

### Built

- `parser/model_validator`: rules V1 to V9 over a finished SystemModel. Every
  finding has a severity, a rule id, a model path, a message and a one-line
  hint. It reports everything in one run and never changes the model.
- `docs/validator_rules.md`: each rule labelled as AUTOSAR or project.
- `tests/test_validator.cpp`: one test per rule. Each takes a good model,
  breaks one thing, and expects exactly one finding. The good models must
  give none.
- `tests/data/engine_broken.arxml` and its mapping: the Engine files with
  three deliberate breaks, checked end to end.
- `tools/model_dump`: loads ARXML and mapping, prints the model to stdout and
  the findings to stderr, exits 1 on any error. `--strict` turns an
  unconnected R-port into an error.

### Decisions

- An unconnected R-port is a warning by default, which is AUTOSAR's normal
  behaviour, and an error with `--strict`, like the spec's optional check.
- An unmapped OperationInvokedEvent is allowed, because the server then runs
  as a direct call. If the server does not allow concurrent invocation, all
  of its callers must run in one task.
- The validator has its own library that links only the model, so it works
  on hand-built models as well as parsed ones.

### Output

    error V6 EngineMonitor.OnEngineSpeed: event is not mapped to any task
      hint: add an event-to-task entry for it in the mapping file
    warning V7 EngineMonitor.CheckSpeed: receives EngineSpeed on SpeedIn, but no connected sender writes it
      hint: add a send access point for it in a sending runnable
    error V9 EngineSensor.Every10ms: period is 10 ms but Alarm_10ms activates Task_10ms every 20 ms
      hint: set cycle-ms of Alarm_10ms to 10, or map the event to a task with a 10 ms alarm

ctest:

    100% tests passed, 0 tests failed out of 28

### Learned

- Every comparison with NaN is false, so `period <= 0` lets NaN through.
  The validator checks `!(period > 0)` instead.
- A rule needs a test in both directions. The direct-call rule is tested
  with two callers in one task (clean) and in two tasks (error), so it
  cannot pass by firing on everything.
- `EXPECT_EQ` is a macro and splits its arguments at commas, so a braced
  list with commas has to be wrapped in parentheses.
- Sending the dump to stdout and findings to stderr lets the dump be saved to
  a file while the findings still show on screen.

### Next

BUILD 4: the RTE generator, sender-receiver first.

## 2026-12-09: BUILD 4, RTE generator for sender-receiver data

### Built

- `generator/`: a name mangler, a code writer and the generator. It writes
  one `Rte_<Component>.h` per component and one `Rte.c`, as strings, so tests
  can compare them without touching the disk.
- `rte/Std_Types.h` and `rte/Rte.h`: hand-written platform types,
  `Std_ReturnType` and `RTE_E_OK`.
- `tools/rte_generator`: parse, validate, stop on any error, generate.
- `swc/engine/`: EngineSensor writes EngineSpeed, EngineMonitor reads it.
  Neither knows the other exists. The wire is only in the ARXML.
- CMake runs the generator whenever the ARXML, the mapping or the generator
  changes, and builds `demo_engine` from the generated code.
- Golden files in `tests/golden/engine`, compared byte for byte.
- A same-names fixture: TwinA and TwinB both use `Rte_Write_Out_Value` and
  `Rte_Read_In_Value`. It is generated, compiled and run as a test.

### Decisions

- Generate instead of looking connections up at runtime. Every connection is
  known before the software runs, so each write is a plain assignment to the
  receiver's buffer.
- The defined function carries the component type
  (`Rte_Write_EngineSensor_SpeedOut_EngineSpeed`). The component's own code
  uses the short name, mapped by a `#define` in its own header.
- One buffer per receiving port and data element, owned by the receiver.
  Several senders feeding one receiver write into the same buffer, so the
  reader sees whichever wrote last.
- Queued data, client-server calls and struct types fail generation with a
  clear message until they are implemented.

### Output

    EngineMonitor: EngineSpeed = 0
    EngineMonitor: EngineSpeed = 800
    EngineMonitor: EngineSpeed = 900
    EngineMonitor: EngineSpeed = 1000

After changing only the init value in engine.arxml from 0 to 500 and
rebuilding, the first line became `EngineSpeed = 500`. No C file was edited.

ctest:

    100% tests passed, 0 tests failed out of 33

### Learned

- `extern "C"` in a generated header lets C++ code call C functions; without
  it C++ looks for a mangled name and the link fails.
- A `static` variable in a C file is visible only inside that file, so
  components can reach a buffer only through the RTE functions.
- In C, `uint16 + 100u` is computed in a wider type. The cast back to
  `uint16` makes the wrap-around explicit.
- Generated headers must be listed as sources of the target, so CMake runs
  the generator before compiling any file that includes them.
- A program's exit code can be a test: `add_test` treats 0 as a pass.

### Next

BUILD 5: client-server calls and queued sender-receiver data.

## 2026-12-09: BUILD 5, queued data and client-server calls

### Built

- `rte/Rte_Queue`: a fixed-capacity circular queue in C. Push returns
  RTE_E_LIMIT when full and remembers the loss. Pop returns RTE_E_NO_DATA when
  empty, and RTE_E_LOST_DATA once after a loss.
- `rte_runtime`: a small C library with the hand-written RTE support code.
- The generator now emits Rte_Send and Rte_Receive for queued data, with
  static queue storage sized from QUEUE-LENGTH.
- The generator now emits Rte_Call as a direct call into the server runnable,
  the server prototype in the server's header, and one RTE_E_<Interface>_<Error>
  define per application error.
- Two new fixtures, each generated, compiled and run as a test: Keypad to
  Display with a queue of 8, and Client to Calculator with Add.

### Decisions

- Queue logic is written and tested once, by hand. The generator only creates
  the storage and the queue struct for each receiving port.
- When a queue is full, the new value is dropped and the old ones are kept,
  so the receiver sees the oldest data first.
- Rte_Call is a direct call. It is only safe when the server allows
  concurrent invocation or all callers share one task, which the validator
  already checks (V6).
- The server prototype returns Std_ReturnType when the operation has possible
  errors, and void otherwise.

### Output

Queue test (length 8, nine sends, then receives until empty):

    queue test passed

Client-server test:

    Add(2, 3) returned 0, result 5
    Add(INT32_MAX, 1) returned 1, result -1
    client-server test passed

ctest:

    100% tests passed, 0 tests failed out of 38

### Learned

- RTE_E_LOST_DATA is an overlay bit added to another code, so it is tested
  with a mask, not with ==.
- A circular buffer never shifts elements: head and count are enough, and
  the next slot is (head + count) % capacity.
- Signed overflow is undefined behaviour in C, so the server checks whether
  a + b would overflow before adding.
- OUT arguments are pointers so the server can write into the caller's
  variable. On an error the server leaves them untouched.

### Open

- Check the return code values (0, 64, 130, 131) against Table 5.4, and the
  RTE_E_<Interface>_<Error> naming and the server prototype's return type
  against the RTE specification.

### Next

BUILD 6: the OS layer, which starts with the scheduler execution model decision.

## 2026-12-09: BUILD 6, the OS layer

### Built

- `os/`: tasks, alarms, events and resources, a fixed-priority preemptive
  scheduler on virtual ticks, and a trace of every activation, preemption
  and termination.
- Resource ceilings are computed from the tasks that take each resource.
- Tests for preemption order, priority inversion with and without the
  ceiling, events, periodic alarms and the activation limit.

### Decisions

- The scheduler is a virtual-tick simulation, not real threads. VM A has
  `ulimit -r` at 0, 4 CPUs, and real-time throttling at 950000 of every
  1000000 microseconds. Real threads would need extra privileges, pinning to
  one CPU, and would give results that vary between runs. The simulation is
  deterministic, and every trace says that preemption is modelled.
- A task body is a list of steps. Only Work takes time.
- At equal priority the running task keeps the CPU.

### Output

    preemption: modelled: virtual ticks, preemption only between ticks and between steps
      0 Low activated
      0 Low starts
      1 Mid activated
      1 Mid preempts Low
      2 High activated
      2 High preempts Mid
      3 High terminates
      3 Mid resumes
      4 Mid terminates
      4 Low resumes
      7 Low terminates

Priority inversion. High's blocking in ticks; Low holds R for 3 ticks:

    medium work, without ceiling, with ceiling
      0, 2, 2
      2, 4, 2
      4, 6, 2
      8, 10, 2

ctest:

    100% tests passed, 0 tests failed out of 44

### Learned

- Without the ceiling, High's blocking grows with work that has nothing to
  do with the resource. That is the Mars Pathfinder bug, which was fixed by
  turning on priority inheritance for the lock.
- With the immediate priority ceiling, a task holding a resource runs at the
  highest priority of any task that uses it, so High waits at most one
  critical section of a lower task.
- A test cannot observe "unbounded". It can show a trend: blocking that grows
  with medium work, against blocking that stays flat.
- A program counter per task is all a preempted task needs to resume where it
  stopped.

### Next

BUILD 7: map RTE events to tasks and generate the task bodies.

## 2026-12-10: BUILD 7, generated task bodies on the OS

### Built

- The generator now writes task bodies into Rte.c from the event-to-task
  mapping, in position order, plus task and alarm tables and Rte_Start.
- Data received and init events are pending flags. A write sets the flag,
  and activates the receiving task when the writer runs in another task.
- `rte/Rte_OsConfig.h`: the table layout shared by the generated C code and
  the OS.
- `os/rte_glue`: builds the OS from the generated tables, runs Rte_Start once
  at StartOS, and provides Rte_ActivateTask to generated code.
- The OS can activate tasks from inside a running task and hand every trace
  line to a sink for live output.
- `demo_engine` now runs on the OS. The hand-written main that called the
  runnables directly is gone.
- The engine golden file was updated after reading the diff line by line.

### Decisions

- A runnable is not schedulable, a task is. The mapping places events, not
  runnables, so one runnable can be triggered from different tasks.
- The engine application is compiled once as an object library and reused by
  the demo and its test, so the generator never runs twice in parallel.

### Output

    preemption: modelled: virtual ticks, preemption only between ticks and between steps
    0 Task_10ms starts
    EngineMonitor: EngineSpeed = 800
    10 Task_10ms starts
    EngineMonitor: EngineSpeed = 900
    20 Task_10ms starts
    EngineMonitor: EngineSpeed = 1000

The change demo. I changed only the TimingEvent period in engine.arxml to
0.1, added Task_100ms and Alarm_100ms to the mapping, and mapped the event to
Task_100ms. `git diff --stat` listed only those two files. After
`cmake --build build`:

    0 Task_100ms starts
    0 Task_10ms preempts Task_100ms
    EngineMonitor: EngineSpeed = 800
    100 Task_100ms starts
    100 Task_10ms preempts Task_100ms
    EngineMonitor: EngineSpeed = 900
    200 Task_100ms starts
    200 Task_10ms preempts Task_100ms
    EngineMonitor: EngineSpeed = 1000

ctest:

    100% tests passed, 0 tests failed out of 47

### Learned

- A task body is just a C function that calls runnables in mapping order.
  The OS schedules tasks and never sees a runnable.
- Clearing a pending flag before calling the runnable means data that
  arrives while the runnable runs is not lost.
- Activating a task from inside itself is a lost activation, so the
  generator only activates a different task.
- The linker needs every function an object file refers to, even one that is
  never called, which is why the fixtures without an OS need small stubs.
- One custom command output used by two targets can make a parallel build run
  the generator twice. An object library gives it one owner.

### Next

BUILD 8: exclusive areas, and the torn struct shown failing first.
