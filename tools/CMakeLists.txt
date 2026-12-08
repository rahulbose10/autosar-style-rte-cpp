add_executable(model_dump model_dump.cpp)
target_link_libraries(model_dump PRIVATE rte_parser rte_validator)
target_compile_options(model_dump PRIVATE -Wall -Wextra)
