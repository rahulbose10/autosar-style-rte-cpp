add_executable(model_dump model_dump.cpp)
target_link_libraries(model_dump PRIVATE rte_parser rte_validator)
target_compile_options(model_dump PRIVATE -Wall -Wextra)

add_executable(rte_generator rte_generator.cpp)
target_link_libraries(rte_generator PRIVATE rte_parser rte_validator rte_codegen)
target_compile_options(rte_generator PRIVATE -Wall -Wextra)
