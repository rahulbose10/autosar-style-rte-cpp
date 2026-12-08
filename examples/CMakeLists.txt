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

add_executable(demo_engine
  demo_engine_main.c
  ${PROJECT_SOURCE_DIR}/swc/engine/EngineSensor.c
  ${PROJECT_SOURCE_DIR}/swc/engine/EngineMonitor.c
  ${ENGINE_GEN_FILES}
)
target_include_directories(demo_engine PRIVATE ${PROJECT_SOURCE_DIR}/rte ${ENGINE_GEN_DIR})
target_compile_options(demo_engine PRIVATE -Wall -Wextra)
set_target_properties(demo_engine PROPERTIES
  C_STANDARD 99
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF
)
