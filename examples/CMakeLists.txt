# The engine RTE is generated at build time, never committed. The command
# reruns whenever the ARXML, the mapping file or the generator changes, so
# editing examples/engine.arxml and running `cmake --build build` regenerates
# and recompiles in one step.
set(ENGINE_GEN_DIR ${CMAKE_BINARY_DIR}/generated/engine)
set(ENGINE_GEN_FILES
  ${ENGINE_GEN_DIR}/Rte_EngineSensor.h
  ${ENGINE_GEN_DIR}/Rte_EngineMonitor.h
  ${ENGINE_GEN_DIR}/Rte.c
)

add_custom_command(
  OUTPUT ${ENGINE_GEN_FILES}
  COMMAND rte_generator examples/engine.arxml -o ${ENGINE_GEN_DIR}
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
  DEPENDS
    rte_generator
    ${PROJECT_SOURCE_DIR}/examples/engine.arxml
    ${PROJECT_SOURCE_DIR}/examples/engine_mapping.xml
  COMMENT "Generating the engine RTE from examples/engine.arxml"
  VERBATIM
)

# The engine application compiled once, as an object library: the generated
# RTE plus the components. Both programs below reuse these objects. If both
# listed the generated files themselves, a parallel build could run the
# generator twice at the same time.
add_library(engine_app OBJECT
  ${PROJECT_SOURCE_DIR}/swc/engine/EngineSensor.c
  ${PROJECT_SOURCE_DIR}/swc/engine/EngineMonitor.c
  ${ENGINE_GEN_FILES}
)
target_include_directories(engine_app PRIVATE ${ENGINE_GEN_DIR})
target_link_libraries(engine_app PRIVATE rte_runtime)
target_compile_options(engine_app PRIVATE -Wall -Wextra)
set_target_properties(engine_app PROPERTIES
  C_STANDARD 99
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF
)

add_executable(demo_engine demo_engine_main.cpp $<TARGET_OBJECTS:engine_app>)
target_link_libraries(demo_engine PRIVATE rte_glue)
target_compile_options(demo_engine PRIVATE -Wall -Wextra)

add_executable(test_engine_system test_engine_system.cpp $<TARGET_OBJECTS:engine_app>)
target_link_libraries(test_engine_system PRIVATE rte_glue GTest::gtest_main)
target_compile_options(test_engine_system PRIVATE -Wall -Wextra)
include(GoogleTest)
gtest_discover_tests(test_engine_system)
