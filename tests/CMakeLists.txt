add_executable(test_sanity test_sanity.cpp)

target_link_libraries(test_sanity PRIVATE GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(test_sanity)

add_executable(test_metamodel test_metamodel.cpp)
target_link_libraries(test_metamodel PRIVATE rte_model GTest::gtest_main)
target_compile_options(test_metamodel PRIVATE -Wall -Wextra)
gtest_discover_tests(test_metamodel)

add_executable(test_parser test_parser.cpp)
target_link_libraries(test_parser PRIVATE rte_parser GTest::gtest_main)
target_compile_options(test_parser PRIVATE -Wall -Wextra)
# Tests run from the build folder, so they need the absolute path of the
# source folder to find examples/ and tests/data/.
target_compile_definitions(test_parser PRIVATE RTE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
gtest_discover_tests(test_parser)

add_executable(test_validator test_validator.cpp)
target_link_libraries(test_validator PRIVATE rte_validator rte_parser GTest::gtest_main)
target_compile_options(test_validator PRIVATE -Wall -Wextra)
target_compile_definitions(test_validator PRIVATE RTE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
gtest_discover_tests(test_validator)

add_executable(test_generator test_generator.cpp)
target_link_libraries(test_generator PRIVATE rte_codegen rte_parser GTest::gtest_main)
target_compile_options(test_generator PRIVATE -Wall -Wextra)
target_compile_definitions(test_generator PRIVATE RTE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
gtest_discover_tests(test_generator)

# The same-names fixture, generated and compiled for real, then run as a test.
set(TWINS_GEN_DIR ${CMAKE_BINARY_DIR}/generated/twins)
set(TWINS_GEN_FILES
  ${TWINS_GEN_DIR}/Rte_TwinA.h
  ${TWINS_GEN_DIR}/Rte_TwinB.h
  ${TWINS_GEN_DIR}/Rte.c
)
add_custom_command(
  OUTPUT ${TWINS_GEN_FILES}
  COMMAND rte_generator tests/data/twins.arxml -o ${TWINS_GEN_DIR}
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
  DEPENDS
    rte_generator
    ${PROJECT_SOURCE_DIR}/tests/data/twins.arxml
    ${PROJECT_SOURCE_DIR}/tests/data/twins_mapping.xml
  COMMENT "Generating the RTE for the same-names fixture"
  VERBATIM
)
add_executable(twins_check twins/twin_a.c twins/twin_b.c twins/twins_main.c ${TWINS_GEN_FILES})
target_include_directories(twins_check PRIVATE ${PROJECT_SOURCE_DIR}/rte ${TWINS_GEN_DIR})
target_compile_options(twins_check PRIVATE -Wall -Wextra)
set_target_properties(twins_check PROPERTIES
  C_STANDARD 99
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF
)
add_test(NAME Generator.TwinsRunEndToEnd COMMAND twins_check)

# The queued-data fixture: generated, compiled with the hand-written queue,
# and run as the BUILD 5 queue test.
set(QUEUE_GEN_DIR ${CMAKE_BINARY_DIR}/generated/queue)
set(QUEUE_GEN_FILES
  ${QUEUE_GEN_DIR}/Rte_Keypad.h
  ${QUEUE_GEN_DIR}/Rte_Display.h
  ${QUEUE_GEN_DIR}/Rte.c
)
add_custom_command(
  OUTPUT ${QUEUE_GEN_FILES}
  COMMAND rte_generator tests/data/queue.arxml -o ${QUEUE_GEN_DIR}
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
  DEPENDS
    rte_generator
    ${PROJECT_SOURCE_DIR}/tests/data/queue.arxml
    ${PROJECT_SOURCE_DIR}/tests/data/queue_mapping.xml
  COMMENT "Generating the RTE for the queued-data fixture"
  VERBATIM
)
add_executable(queue_check queue/queue_main.c queue/queue_runnables.c ${QUEUE_GEN_FILES})
target_include_directories(queue_check PRIVATE ${QUEUE_GEN_DIR})
target_link_libraries(queue_check PRIVATE rte_runtime)
target_compile_options(queue_check PRIVATE -Wall -Wextra)
set_target_properties(queue_check PROPERTIES
  C_STANDARD 99
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF
)
add_test(NAME Generator.QueueSemantics COMMAND queue_check)

# The client-server fixture: generated, compiled with the calculator and the
# client, and run as the BUILD 5 client-server test.
set(CALC_GEN_DIR ${CMAKE_BINARY_DIR}/generated/calc)
set(CALC_GEN_FILES
  ${CALC_GEN_DIR}/Rte_Calculator.h
  ${CALC_GEN_DIR}/Rte_Client.h
  ${CALC_GEN_DIR}/Rte.c
)
add_custom_command(
  OUTPUT ${CALC_GEN_FILES}
  COMMAND rte_generator tests/data/calc.arxml -o ${CALC_GEN_DIR}
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
  DEPENDS
    rte_generator
    ${PROJECT_SOURCE_DIR}/tests/data/calc.arxml
    ${PROJECT_SOURCE_DIR}/tests/data/calc_mapping.xml
  COMMENT "Generating the RTE for the client-server fixture"
  VERBATIM
)
add_executable(calc_check calc/calculator.c calc/client.c calc/calc_main.c calc/calc_no_os.c ${CALC_GEN_FILES})
target_include_directories(calc_check PRIVATE ${CALC_GEN_DIR})
target_link_libraries(calc_check PRIVATE rte_runtime)
target_compile_options(calc_check PRIVATE -Wall -Wextra)
set_target_properties(calc_check PROPERTIES
  C_STANDARD 99
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF
)
add_test(NAME Generator.ClientServerCall COMMAND calc_check)

add_executable(test_os test_os.cpp)
target_link_libraries(test_os PRIVATE rte_os GTest::gtest_main)
target_compile_options(test_os PRIVATE -Wall -Wextra)
gtest_discover_tests(test_os)
